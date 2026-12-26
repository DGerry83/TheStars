#include "D3D11ResourceFactory.h"

#include <limits>
#include <string>
#include <utility>

namespace
{
using Microsoft::WRL::ComPtr;
using namespace TheStars;

const char* SafeStageName(const char* stageName) noexcept
{
    return (stageName != nullptr && stageName[0] != '\0') ? stageName : "d3d11Resource";
}

Error MakeInvalidInputError(const char* stageName, const char* reason)
{
    Error error(ErrorCode::InvalidInput, reason);
    error.Field = SafeStageName(stageName);
    return error;
}

Error MakeCreationError(HRESULT hr, const char* stageName)
{
    const bool deviceRemoved = hr == DXGI_ERROR_DEVICE_REMOVED
        || hr == DXGI_ERROR_DEVICE_RESET
        || hr == DXGI_ERROR_DEVICE_HUNG;
    const char* stage = SafeStageName(stageName);
    Error error(
        deviceRemoved ? ErrorCode::DeviceRemoved : ErrorCode::RenderInitializationFailed,
        std::string("D3D11 resource stage '") + stage + "' failed");
    error.Field = stage;
    error.PlatformCode = static_cast<std::int64_t>(hr);
    return error;
}

bool HasValidInitialData(const D3D11_SUBRESOURCE_DATA* initialData) noexcept
{
    return initialData == nullptr || initialData->pSysMem != nullptr;
}

template <typename TInterface, typename TCreate>
Result<ComPtr<TInterface>> FinishCreation(TCreate&& createFunc, const char* stageName, D3D11FaultContext* faultContext)
{
    bool failBefore = false;
    bool failAfter = false;
    HRESULT faultHr = E_FAIL;
    if (faultContext != nullptr)
    {
        ++faultContext->FactoryCalls;
        if (faultContext->FactoryFailOnCall != 0U && faultContext->FactoryCalls == faultContext->FactoryFailOnCall)
        {
            failBefore = !faultContext->FactoryFailAfterCreate;
            failAfter = faultContext->FactoryFailAfterCreate;
            faultHr = static_cast<HRESULT>(faultContext->FactoryFailureHresult);
        }
    }
    if (failBefore)
    {
        return Result<ComPtr<TInterface>>::Failure(MakeCreationError(faultHr, stageName));
    }

    TInterface* raw = nullptr;
    const HRESULT hr = createFunc(&raw);
    ComPtr<TInterface> result;
    result.Attach(raw);
    if (FAILED(hr) || result == nullptr || failAfter)
    {
        const HRESULT resolvedHr = FAILED(hr) ? hr : (failAfter ? faultHr : static_cast<HRESULT>(E_FAIL));
        return Result<ComPtr<TInterface>>::Failure(MakeCreationError(resolvedHr, stageName));
    }
    return Result<ComPtr<TInterface>>::Success(std::move(result));
}
}

namespace TheStars
{
Result<ComPtr<ID3D11Buffer>> D3D11ResourceFactory::CreateBuffer(
    ID3D11Device* device,
    const D3D11_BUFFER_DESC& desc,
    const D3D11_SUBRESOURCE_DATA* initialData,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr)
    {
        return Result<ComPtr<ID3D11Buffer>>::Failure(
            MakeInvalidInputError(stageName, "CreateBuffer requires a non-null device"));
    }
    if (desc.ByteWidth == 0)
    {
        return Result<ComPtr<ID3D11Buffer>>::Failure(
            MakeInvalidInputError(stageName, "CreateBuffer requires non-zero ByteWidth"));
    }
    if ((desc.MiscFlags & D3D11_RESOURCE_MISC_BUFFER_STRUCTURED) != 0
        && (desc.StructureByteStride == 0 || desc.ByteWidth % desc.StructureByteStride != 0))
    {
        return Result<ComPtr<ID3D11Buffer>>::Failure(MakeInvalidInputError(
            stageName, "Structured CreateBuffer ByteWidth must be a non-zero StructureByteStride multiple"));
    }
    if (!HasValidInitialData(initialData))
    {
        return Result<ComPtr<ID3D11Buffer>>::Failure(
            MakeInvalidInputError(stageName, "CreateBuffer initialData has null pSysMem"));
    }

    return FinishCreation<ID3D11Buffer>(
        [&](ID3D11Buffer** out) { return device->CreateBuffer(&desc, initialData, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11Buffer>> D3D11ResourceFactory::CreateStructuredBuffer(
    ID3D11Device* device,
    std::uint32_t elementSize,
    std::uint32_t elementCount,
    bool withUnorderedAccess,
    const void* initialData,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr)
    {
        return Result<ComPtr<ID3D11Buffer>>::Failure(
            MakeInvalidInputError(stageName, "CreateStructuredBuffer requires a non-null device"));
    }
    if (elementSize == 0 || elementCount == 0)
    {
        return Result<ComPtr<ID3D11Buffer>>::Failure(
            MakeInvalidInputError(stageName, "CreateStructuredBuffer requires non-zero element size and count"));
    }
    if (elementCount > (std::numeric_limits<std::uint32_t>::max)() / elementSize)
    {
        return Result<ComPtr<ID3D11Buffer>>::Failure(
            MakeInvalidInputError(stageName, "CreateStructuredBuffer byte size overflows UINT32"));
    }

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = elementSize * elementCount;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = static_cast<UINT>(D3D11_BIND_SHADER_RESOURCE);
    if (withUnorderedAccess)
    {
        desc.BindFlags = static_cast<UINT>(desc.BindFlags | D3D11_BIND_UNORDERED_ACCESS);
    }
    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    desc.StructureByteStride = elementSize;

    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = initialData;
    return CreateBuffer(device, desc, initialData != nullptr ? &data : nullptr, stageName, faultContext);
}

Result<ComPtr<ID3D11Texture2D>> D3D11ResourceFactory::CreateTexture2D(
    ID3D11Device* device,
    const D3D11_TEXTURE2D_DESC& desc,
    const D3D11_SUBRESOURCE_DATA* initialData,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr)
    {
        return Result<ComPtr<ID3D11Texture2D>>::Failure(
            MakeInvalidInputError(stageName, "CreateTexture2D requires a non-null device"));
    }
    if (desc.Width == 0 || desc.Height == 0 || desc.ArraySize == 0 || desc.SampleDesc.Count == 0)
    {
        return Result<ComPtr<ID3D11Texture2D>>::Failure(
            MakeInvalidInputError(stageName, "CreateTexture2D dimensions and sample count must be non-zero"));
    }
    if (!HasValidInitialData(initialData))
    {
        return Result<ComPtr<ID3D11Texture2D>>::Failure(
            MakeInvalidInputError(stageName, "CreateTexture2D initialData has null pSysMem"));
    }

    return FinishCreation<ID3D11Texture2D>(
        [&](ID3D11Texture2D** out) { return device->CreateTexture2D(&desc, initialData, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11RenderTargetView>> D3D11ResourceFactory::CreateRenderTargetView(
    ID3D11Device* device,
    ID3D11Resource* resource,
    const D3D11_RENDER_TARGET_VIEW_DESC* desc,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr || resource == nullptr)
    {
        return Result<ComPtr<ID3D11RenderTargetView>>::Failure(
            MakeInvalidInputError(stageName, "CreateRenderTargetView requires non-null device and resource"));
    }
    return FinishCreation<ID3D11RenderTargetView>(
        [&](ID3D11RenderTargetView** out) { return device->CreateRenderTargetView(resource, desc, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11ShaderResourceView>> D3D11ResourceFactory::CreateShaderResourceView(
    ID3D11Device* device,
    ID3D11Resource* resource,
    const D3D11_SHADER_RESOURCE_VIEW_DESC* desc,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr || resource == nullptr)
    {
        return Result<ComPtr<ID3D11ShaderResourceView>>::Failure(
            MakeInvalidInputError(stageName, "CreateShaderResourceView requires non-null device and resource"));
    }
    return FinishCreation<ID3D11ShaderResourceView>(
        [&](ID3D11ShaderResourceView** out) { return device->CreateShaderResourceView(resource, desc, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11UnorderedAccessView>> D3D11ResourceFactory::CreateUnorderedAccessView(
    ID3D11Device* device,
    ID3D11Resource* resource,
    const D3D11_UNORDERED_ACCESS_VIEW_DESC* desc,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr || resource == nullptr)
    {
        return Result<ComPtr<ID3D11UnorderedAccessView>>::Failure(
            MakeInvalidInputError(stageName, "CreateUnorderedAccessView requires non-null device and resource"));
    }
    return FinishCreation<ID3D11UnorderedAccessView>(
        [&](ID3D11UnorderedAccessView** out) { return device->CreateUnorderedAccessView(resource, desc, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11BlendState>> D3D11ResourceFactory::CreateBlendState(
    ID3D11Device* device,
    const D3D11_BLEND_DESC& desc,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr)
    {
        return Result<ComPtr<ID3D11BlendState>>::Failure(
            MakeInvalidInputError(stageName, "CreateBlendState requires a non-null device"));
    }
    return FinishCreation<ID3D11BlendState>(
        [&](ID3D11BlendState** out) { return device->CreateBlendState(&desc, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11RasterizerState>> D3D11ResourceFactory::CreateRasterizerState(
    ID3D11Device* device,
    const D3D11_RASTERIZER_DESC& desc,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr)
    {
        return Result<ComPtr<ID3D11RasterizerState>>::Failure(
            MakeInvalidInputError(stageName, "CreateRasterizerState requires a non-null device"));
    }
    return FinishCreation<ID3D11RasterizerState>(
        [&](ID3D11RasterizerState** out) { return device->CreateRasterizerState(&desc, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11DepthStencilState>> D3D11ResourceFactory::CreateDepthStencilState(
    ID3D11Device* device,
    const D3D11_DEPTH_STENCIL_DESC& desc,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr)
    {
        return Result<ComPtr<ID3D11DepthStencilState>>::Failure(
            MakeInvalidInputError(stageName, "CreateDepthStencilState requires a non-null device"));
    }
    return FinishCreation<ID3D11DepthStencilState>(
        [&](ID3D11DepthStencilState** out) { return device->CreateDepthStencilState(&desc, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11SamplerState>> D3D11ResourceFactory::CreateSamplerState(
    ID3D11Device* device,
    const D3D11_SAMPLER_DESC& desc,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr)
    {
        return Result<ComPtr<ID3D11SamplerState>>::Failure(
            MakeInvalidInputError(stageName, "CreateSamplerState requires a non-null device"));
    }
    return FinishCreation<ID3D11SamplerState>(
        [&](ID3D11SamplerState** out) { return device->CreateSamplerState(&desc, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11VertexShader>> D3D11ResourceFactory::CreateVertexShader(
    ID3D11Device* device,
    const void* bytecode,
    std::size_t bytecodeSize,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr || bytecode == nullptr || bytecodeSize == 0)
    {
        return Result<ComPtr<ID3D11VertexShader>>::Failure(MakeInvalidInputError(
            stageName, "CreateVertexShader requires non-null device and non-empty bytecode"));
    }
    return FinishCreation<ID3D11VertexShader>(
        [&](ID3D11VertexShader** out) { return device->CreateVertexShader(bytecode, bytecodeSize, nullptr, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11PixelShader>> D3D11ResourceFactory::CreatePixelShader(
    ID3D11Device* device,
    const void* bytecode,
    std::size_t bytecodeSize,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr || bytecode == nullptr || bytecodeSize == 0)
    {
        return Result<ComPtr<ID3D11PixelShader>>::Failure(MakeInvalidInputError(
            stageName, "CreatePixelShader requires non-null device and non-empty bytecode"));
    }
    return FinishCreation<ID3D11PixelShader>(
        [&](ID3D11PixelShader** out) { return device->CreatePixelShader(bytecode, bytecodeSize, nullptr, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11ComputeShader>> D3D11ResourceFactory::CreateComputeShader(
    ID3D11Device* device,
    const void* bytecode,
    std::size_t bytecodeSize,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr || bytecode == nullptr || bytecodeSize == 0)
    {
        return Result<ComPtr<ID3D11ComputeShader>>::Failure(MakeInvalidInputError(
            stageName, "CreateComputeShader requires non-null device and non-empty bytecode"));
    }
    return FinishCreation<ID3D11ComputeShader>(
        [&](ID3D11ComputeShader** out) { return device->CreateComputeShader(bytecode, bytecodeSize, nullptr, out); },
        stageName,
        faultContext);
}

Result<ComPtr<ID3D11InputLayout>> D3D11ResourceFactory::CreateInputLayout(
    ID3D11Device* device,
    const void* shaderBytecode,
    std::size_t shaderBytecodeSize,
    const D3D11_INPUT_ELEMENT_DESC* elements,
    std::size_t elementCount,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr || shaderBytecode == nullptr || shaderBytecodeSize == 0
        || elements == nullptr || elementCount == 0
        || elementCount > (std::numeric_limits<UINT>::max)())
    {
        return Result<ComPtr<ID3D11InputLayout>>::Failure(MakeInvalidInputError(
            stageName, "CreateInputLayout requires non-null device, bytecode, and non-empty element array"));
    }
    return FinishCreation<ID3D11InputLayout>(
        [&](ID3D11InputLayout** out)
        {
            return device->CreateInputLayout(
                elements,
                static_cast<UINT>(elementCount),
                shaderBytecode,
                shaderBytecodeSize,
                out);
        },
        stageName,
        faultContext);
}

Result<RenderTargetTextureResources> D3D11ResourceFactory::CreateRenderTargetTexture(
    ID3D11Device* device,
    std::uint32_t width,
    std::uint32_t height,
    DXGI_FORMAT format,
    UINT extraBindFlags,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    const std::string base = SafeStageName(stageName);
    if (device == nullptr || width == 0 || height == 0)
    {
        return Result<RenderTargetTextureResources>::Failure(
            MakeInvalidInputError(stageName, "CreateRenderTargetTexture requires non-null device and non-zero dimensions"));
    }

    const std::string textureLabel = base + ".texture";
    const std::string rtvLabel = base + ".rtv";
    const std::string srvLabel = base + ".srv";

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = static_cast<UINT>(D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE) | extraBindFlags;

    auto texture = CreateTexture2D(device, desc, nullptr, textureLabel.c_str(), faultContext);
    if (texture.HasError())
    {
        return Result<RenderTargetTextureResources>::Failure(texture.Error());
    }

    RenderTargetTextureResources bundle;
    bundle.Texture = std::move(texture).Value();

    auto rtv = CreateRenderTargetView(device, bundle.Texture.Get(), nullptr, rtvLabel.c_str(), faultContext);
    if (rtv.HasError())
    {
        return Result<RenderTargetTextureResources>::Failure(rtv.Error());
    }
    bundle.Rtv = std::move(rtv).Value();

    auto srv = CreateShaderResourceView(device, bundle.Texture.Get(), nullptr, srvLabel.c_str(), faultContext);
    if (srv.HasError())
    {
        return Result<RenderTargetTextureResources>::Failure(srv.Error());
    }
    bundle.Srv = std::move(srv).Value();

    return Result<RenderTargetTextureResources>::Success(std::move(bundle));
}
}
