
#include "xmaterial_xgpu_rsc_loader.h"
#include "xmaterial_runtime.h"
#include <format>
#include "dependencies/xserializer/source/xserializer.h"
#include "dependencies/xresource_guid/source/bridges/xresource_xproperty_bridge.h"

//
// We will register the loader
//
inline static auto s_MaterialRegistrations = xresource::common_registrations<xrsc::material_type_guid_v>{};

//------------------------------------------------------------------

xresource::loader< xrsc::material_type_guid_v >::data_type* xresource::loader< xrsc::material_type_guid_v >::Load( xresource::mgr& Mgr, const full_guid& GUID )
{
    // E61: no device (the windowless editor, a server): a resource that only draws is not loaded - every caller handles null
    if (!Mgr.getUserData<resource_mgr_user_data>().m_Device.m_Private) return nullptr;
    auto&           UserData    = Mgr.getUserData<resource_mgr_user_data>();
    std::wstring    Path        = Mgr.getResourcePath(GUID, type_name_v);
    xmaterial::rt*  pMaterial   = nullptr;

    static_assert( sizeof(xmaterial::rt) == sizeof(xmaterial::data_file));

    // Load the material. A missing/not-yet-compiled resource is an expected, recoverable case (same
    // reasoning as xtexture_xgpu_rsc_loader.cpp's identical fix) - every caller already handles
    // getResource() returning null, so return null instead of asserting-then-dereferencing a null
    // pMaterial below (a crash in a debug build, silent undefined behaviour in Release).
    xserializer::stream Stream;
    if (auto Err = Stream.Load(Path, pMaterial); Err)
    {
        // said out loud: a material compiled by a compiler older than this runtime's data_file version was refused silently and every mesh drew the checker (2026-11-30)
        xerr::LogMessage<xerr::default_states::FAILURE>(std::format("Material {:X}: could not be read (not compiled yet, or compiled by an older xmaterial compiler: rebuild it)", GUID.m_Instance.m_Value));
        return nullptr;
    }

    xgpu::shader::setup Setup
    { .m_Type   = xgpu::shader::type::bit::FRAGMENT
    , .m_Sharer = xgpu::shader::setup::raw_data{ std::span{reinterpret_cast<const int32_t*>(pMaterial->m_pShader), (std::size_t)pMaterial->m_ShaderSize } }
    };
    // A texture-table material on a bindless device: its bindless twin (the same API either way: instance::CreateMaterial bTextureTable)
    const bool bBindless = pMaterial->m_ShaderSizeBindless && UserData.m_Device.isBindless();
    xgpu::shader::setup SetupHDR
    { .m_Type   = xgpu::shader::type::bit::FRAGMENT
    , .m_Sharer = xgpu::shader::setup::raw_data{ bBindless ? std::span{reinterpret_cast<const int32_t*>(pMaterial->m_pShaderBindless), (std::size_t)pMaterial->m_ShaderSizeBindless }
                                                           : std::span{reinterpret_cast<const int32_t*>(pMaterial->m_pShaderHDR), (std::size_t)pMaterial->m_ShaderSizeHDR } }
    };

    // The G-buffer variant (v7; none for a material that does not light with mb_standard_pbr.frag): its bindless twin on a bindless device
    const bool bGBufferBindless = bBindless && pMaterial->m_ShaderSizeGBufferBindless;
    const auto GBufferCode = bGBufferBindless ? std::span{reinterpret_cast<const int32_t*>(pMaterial->m_pShaderGBufferBindless), (std::size_t)pMaterial->m_ShaderSizeGBufferBindless }
                                              : std::span{reinterpret_cast<const int32_t*>(pMaterial->m_pShaderGBuffer), (std::size_t)pMaterial->m_ShaderSizeGBuffer };

    // The tile variant (v8): a bindless device only
    const auto TileCode = bBindless ? std::span{reinterpret_cast<const int32_t*>(pMaterial->m_pShaderTile), (std::size_t)pMaterial->m_ShaderSizeTile } : std::span<const int32_t>{};

    // Must clear the memory before we can recycle it....
    memset(static_cast<void*>(&pMaterial->getShader()),    0, sizeof(pMaterial->getShader()) );
    memset(static_cast<void*>(&pMaterial->getShaderHDR()), 0, sizeof(pMaterial->getShaderHDR()) );
    memset(static_cast<void*>(&pMaterial->getShaderGBuffer()), 0, sizeof(pMaterial->getShaderGBuffer()) );
    memset(static_cast<void*>(&pMaterial->getShaderTile()), 0, sizeof(pMaterial->getShaderTile()) );

    // OK time to create the shader officially. A genuine GPU-side failure (not the "missing resource"
    // case above - the file loaded fine, the shader bytecode itself didn't build), but still not
    // something that should take the whole app down over one bad material - same graceful-failure
    // principle applies.
    if (auto Err = UserData.m_Device.Create(pMaterial->getShader(), Setup); Err)
    {
        return nullptr;
    }
    if (auto Err = UserData.m_Device.Create(pMaterial->getShaderHDR(), SetupHDR); Err)
    {
        return nullptr;
    }
    if (!TileCode.empty())          // (its failure: the raster path)
        (void)UserData.m_Device.Create(pMaterial->getShaderTile(), { .m_Type = xgpu::shader::type::bit::FRAGMENT, .m_Sharer = xgpu::shader::setup::raw_data{ TileCode } });
    if (!GBufferCode.empty())       // (its failure leaves the material out of the G-buffer: it shades its tail exactly)
        (void)UserData.m_Device.Create(pMaterial->getShaderGBuffer(), { .m_Type = xgpu::shader::type::bit::FRAGMENT, .m_Sharer = xgpu::shader::setup::raw_data{ GBufferCode } });

    // Link up all other dependencies. A default texture that fails to resolve (missing/uncompiled
    // itself) is the same expected, recoverable case as every other dependency-resolution loop fixed
    // this session - this slot just stays unresolved; every consumer already renders a fallback.
    for (int i=0; i<pMaterial->m_nDefaultTextures; ++i )
    {
        if( pMaterial->m_pDefaultTextures[i].empty() )
        {
            // Should we try to set the default texture here...
        }
        else
        {
            (void)Mgr.getResource( pMaterial->m_pDefaultTextures[i] );
        }
    }

    // Return the texture
    return pMaterial;
}

//------------------------------------------------------------------

void xresource::loader< xrsc::material_type_guid_v >::Destroy(xresource::mgr& Mgr, data_type&& Data, const full_guid& GUID)
{
    auto& UserData = Mgr.getUserData<resource_mgr_user_data>();

    //
    // Free up dependencies
    //
    for (int i = 0; i < Data.m_nDefaultTextures; ++i)
    {
        if (Data.m_pDefaultTextures[i].empty() == false)
        {
            Mgr.ReleaseRef( Data.m_pDefaultTextures[i] );
        }
    }

    //
    // Free up the shader
    //

    // This function should be destorying the shader
  //  UserData.m_Device.Destroy( std::move(Data.getShader()) );

    //
    // Finally Free the user data
    //
    xserializer::default_memory_handler_v.Free(xserializer::mem_type{ .m_bUnique = true }, &Data);
}

