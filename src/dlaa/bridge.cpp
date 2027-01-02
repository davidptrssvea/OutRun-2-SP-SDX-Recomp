// Optional, process-local NGX bridge. The caller owns a current WGL context.
// All graphics resources stay on the same display adapter, no CPU staging.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <GL/gl.h>
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_helpers.h>
#include <new>
#include <memory>

#define API extern "C" __declspec(dllexport)
using Report = void (*)(const char*, unsigned);
struct Bridge {
    ID3D11Device* dev{};
    ID3D11DeviceContext* ctx{};
    ID3D11Texture2D* textures[4]{};
    NVSDK_NGX_Parameter* params{};
    NVSDK_NGX_Handle* feature{};
    bool initialized{}, held{};
    unsigned width{},height{};
    HANDLE dx{}, objects[4]{};
    HANDLE (WINAPI *open)(void*){};
    BOOL (WINAPI *close)(HANDLE){};
    HANDLE (WINAPI *reg)(HANDLE,void*,GLuint,GLenum,GLenum){};
    BOOL (WINAPI *unreg)(HANDLE,HANDLE){};
    BOOL (WINAPI *lock)(HANDLE,GLint,HANDLE*){};
    BOOL (WINAPI *unlock)(HANDLE,GLint,HANDLE*){};
    Report report{};
    NVSDK_NGX_FeatureCommonInfo info{};
    wchar_t search[2048]{};
    const wchar_t* paths[1]{search};
    bool fail(const char* stage,unsigned rc){report(stage,rc);return false;}
    ~Bridge(){
        if(held)unlock(dx,4,objects);
        if(feature)NVSDK_NGX_D3D11_ReleaseFeature(feature);
        if(params)NVSDK_NGX_D3D11_DestroyParameters(params);
        if(initialized)NVSDK_NGX_D3D11_Shutdown1(dev);
        for(unsigned i=0;i<4;i++){
            if(objects[i])unreg(dx,objects[i]);
            if(textures[i])textures[i]->Release();
        }
        if(dx)close(dx);
        if(ctx)ctx->Release();
        if(dev)dev->Release();
    }
    bool create(unsigned w,unsigned h,const GLuint* names,const wchar_t* folder){
        width=w;height=h;
        if(wcslen(folder)>=_countof(search))return fail("runtime path",0);
        wcscpy_s(search,folder);
#define WGL_LOAD(field,name) field=reinterpret_cast<decltype(field)>(wglGetProcAddress("wglDX" name "NV"));if(!field)return fail(name,0)
        WGL_LOAD(open,"OpenDevice");
        WGL_LOAD(close,"CloseDevice");
        WGL_LOAD(reg,"RegisterObject");
        WGL_LOAD(unreg,"UnregisterObject");
        WGL_LOAD(lock,"LockObjects");
        WGL_LOAD(unlock,"UnlockObjects");
#undef WGL_LOAD
        IDXGIFactory1* factory=nullptr;
        HRESULT hr=CreateDXGIFactory1(IID_PPV_ARGS(&factory));
        if(FAILED(hr))return fail("DXGI",hr);
        for(UINT i=0;!dx;i++){
            IDXGIAdapter1 *ad=nullptr;
            if(FAILED(factory->EnumAdapters1(i,&ad)))break;
            DXGI_ADAPTER_DESC1 desc{};
            if(SUCCEEDED(ad->GetDesc1(&desc))&&desc.VendorId==0x10de&&
                SUCCEEDED(D3D11CreateDevice(ad,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,
                          D3D11_SDK_VERSION,&dev,nullptr,&ctx))){
                dx=open(dev);
                if(!dx){ctx->Release();ctx=nullptr;dev->Release();dev=nullptr;}
            }
            ad->Release();
        }
        factory->Release();
        if(!dx)return fail("NVIDIA D3D11 interop",GetLastError());
        info.PathListInfo={paths,1};
        auto rc=NVSDK_NGX_D3D11_Init_with_ProjectID("56ee1be5-561e-44d3-a35a-b43d22c124b3",
            NVSDK_NGX_ENGINE_TYPE_CUSTOM,"1.0",search,dev,&info);
        if(NVSDK_NGX_FAILED(rc))return fail("NGX init",rc);
        initialized=true;
        rc=NVSDK_NGX_D3D11_GetCapabilityParameters(&params);
        if(NVSDK_NGX_FAILED(rc))return fail("NGX capabilities",rc);
        int available=0;
        rc=params->Get(NVSDK_NGX_Parameter_SuperSampling_Available,&available);
        if(NVSDK_NGX_FAILED(rc)||!available){
            int why=0;params->Get(NVSDK_NGX_Parameter_SuperSampling_FeatureInitResult,&why);
            return fail("SuperSampling unavailable",why);
        }
        NVSDK_NGX_DLSS_Create_Params p{};
        p.Feature.InWidth=p.Feature.InTargetWidth=w;
        p.Feature.InHeight=p.Feature.InTargetHeight=h;
        p.Feature.InPerfQualityValue=NVSDK_NGX_PerfQuality_Value_DLAA;
        p.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
        rc=NGX_D3D11_CREATE_DLSS_EXT(ctx,&feature,params,&p);
        if(NVSDK_NGX_FAILED(rc))return fail("DLAA create",rc);
        const DXGI_FORMAT fmt[]={DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R32_FLOAT,
                                 DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT};
        for(int i=0;i<4;i++){
            D3D11_TEXTURE2D_DESC t{};
            t.Width=w;t.Height=h;t.ArraySize=t.MipLevels=t.SampleDesc.Count=1;
            t.Format=fmt[i];t.Usage=D3D11_USAGE_DEFAULT;
            t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            if(i==3)t.BindFlags|=D3D11_BIND_UNORDERED_ACCESS;
            hr=dev->CreateTexture2D(&t,nullptr,textures+i);
            if(FAILED(hr))return fail("texture",hr);
            // WGL_ACCESS_READ_ONLY_NV for output, READ_WRITE for the three inputs (optional verification).
            objects[i]=reg(dx,textures[i],names[i],GL_TEXTURE_2D,i==3?0:1);
            if(!objects[i])return fail("share texture",GetLastError());
        }
        return true;
    }
};
API Bridge* sdxCreate(unsigned w,unsigned h,const GLuint* names,const wchar_t* dir,Report report){
    std::unique_ptr<Bridge> b(new(std::nothrow) Bridge{});
    if(!b)return nullptr;
    b->report=report;
    if(!b->create(w,h,names,dir))return nullptr;
    return b.release();
}
API void sdxDestroy(Bridge* b){delete b;}
API int sdxAccess(Bridge* b,int acquire){
    if(!!acquire==b->held)return 0;
    if(!(acquire?b->lock:b->unlock)(b->dx,4,b->objects))return b->fail("WGL access",GetLastError());
    b->held=!!acquire;
    return 1;
}
API int sdxEvaluate(Bridge* b,float jitterX,float jitterY,int reset){
    if(b->held)return 0;
    NVSDK_NGX_D3D11_DLSS_Eval_Params e{};
    e.Feature.pInColor=b->textures[0];e.pInDepth=b->textures[1];
    e.pInMotionVectors=b->textures[2];e.Feature.pInOutput=b->textures[3];
    e.InRenderSubrectDimensions={b->width,b->height};
    e.InJitterOffsetX=jitterX;e.InJitterOffsetY=jitterY;e.InReset=reset;
    e.InMVScaleX=e.InMVScaleY=1.f;
    auto rc=NGX_D3D11_EVALUATE_DLSS_EXT(b->ctx,b->feature,b->params,&e);
    if(NVSDK_NGX_FAILED(rc))return b->fail("DLAA evaluate",rc);
    return 1;
}
