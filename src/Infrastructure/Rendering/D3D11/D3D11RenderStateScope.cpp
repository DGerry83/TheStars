#include "D3D11RenderStateScope.h"

namespace TheStars
{
D3D11RenderStateScope::D3D11RenderStateScope(ID3D11DeviceContext* context) noexcept : Context_(context)
{
    if (Context_ == nullptr)
    {
        return;
    }

    ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11DepthStencilView* dsv = nullptr;
    Context_->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtvs, &dsv);
    for (std::size_t i = 0; i < Rtvs_.size(); ++i)
    {
        Rtvs_[i].Attach(rtvs[i]);
    }
    Dsv_.Attach(dsv);

    Context_->OMGetBlendState(BlendState_.GetAddressOf(), BlendFactor_, &SampleMask_);
    Context_->OMGetDepthStencilState(DepthStencilState_.GetAddressOf(), &StencilRef_);
    Context_->RSGetState(RasterizerState_.GetAddressOf());
    UINT viewportCount = static_cast<UINT>(kMaxViewports);
    Context_->RSGetViewports(&viewportCount, Viewports_.data());
    ViewportCount_ = viewportCount < kMaxViewports ? viewportCount : static_cast<UINT>(kMaxViewports);

    UINT vsClassCount = 0;
    UINT psClassCount = 0;
    Context_->VSGetShader(VertexShader_.GetAddressOf(), nullptr, &vsClassCount);
    Context_->PSGetShader(PixelShader_.GetAddressOf(), nullptr, &psClassCount);
    UINT csClassCount = 0;
    Context_->CSGetShader(ComputeShader_.GetAddressOf(), nullptr, &csClassCount);

    ID3D11Buffer* csCb = nullptr;
    Context_->CSGetConstantBuffers(0, 1, &csCb);
    CsConstantBuffer_.Attach(csCb);
    ID3D11ShaderResourceView* csSrv = nullptr;
    Context_->CSGetShaderResources(0, 1, &csSrv);
    CsSrv0_.Attach(csSrv);
    ID3D11UnorderedAccessView* csUavs[kCapturedCsUavSlots] = {};
    Context_->CSGetUnorderedAccessViews(0, static_cast<UINT>(kCapturedCsUavSlots), csUavs);
    for (std::size_t i = 0; i < kCapturedCsUavSlots; ++i)
    {
        CsUavs_[i].Attach(csUavs[i]);
    }

    ID3D11Buffer* vsCb = nullptr;
    Context_->VSGetConstantBuffers(0, 1, &vsCb);
    VsConstantBuffer_.Attach(vsCb);
    ID3D11Buffer* psCb = nullptr;
    Context_->PSGetConstantBuffers(0, 1, &psCb);
    PsConstantBuffer_.Attach(psCb);
    ID3D11SamplerState* psSampler0 = nullptr;
    Context_->PSGetSamplers(0, 1, &psSampler0);
    PsSampler0_.Attach(psSampler0);

    ID3D11ShaderResourceView* vsSrvs[kCapturedSrvSlots] = {};
    ID3D11ShaderResourceView* psSrvs[kCapturedSrvSlots] = {};
    Context_->VSGetShaderResources(0, static_cast<UINT>(kCapturedSrvSlots), vsSrvs);
    Context_->PSGetShaderResources(0, static_cast<UINT>(kCapturedSrvSlots), psSrvs);
    for (std::size_t i = 0; i < kCapturedSrvSlots; ++i)
    {
        VsSrvs_[i].Attach(vsSrvs[i]);
        PsSrvs_[i].Attach(psSrvs[i]);
    }

    Context_->IAGetInputLayout(InputLayout_.GetAddressOf());
    Context_->IAGetPrimitiveTopology(&Topology_);
    ID3D11Buffer* vb0 = nullptr;
    Context_->IAGetVertexBuffers(0, 1, &vb0, &VertexBufferStride_, &VertexBufferOffset_);
    VertexBuffer0_.Attach(vb0);
    ID3D11Buffer* ib = nullptr;
    Context_->IAGetIndexBuffer(&ib, &IndexFormat_, &IndexOffset_);
    IndexBuffer_.Attach(ib);
}

D3D11RenderStateScope::~D3D11RenderStateScope() noexcept
{
    Restore();
}

void D3D11RenderStateScope::Restore() noexcept
{
    if (Restored_)
    {
        return;
    }
    Restored_ = true;
    if (Context_ == nullptr)
    {
        return;
    }

    ID3D11Buffer* vb0 = VertexBuffer0_.Get();
    Context_->IASetInputLayout(InputLayout_.Get());
    Context_->IASetPrimitiveTopology(Topology_);
    Context_->IASetVertexBuffers(0, 1, &vb0, &VertexBufferStride_, &VertexBufferOffset_);
    Context_->IASetIndexBuffer(IndexBuffer_.Get(), IndexFormat_, IndexOffset_);

    ID3D11UnorderedAccessView* nullCsUavs[kCapturedCsUavSlots] = {};
    Context_->CSSetUnorderedAccessViews(0, static_cast<UINT>(kCapturedCsUavSlots), nullCsUavs, nullptr);
    Context_->CSSetShader(ComputeShader_.Get(), nullptr, 0);
    ID3D11Buffer* csCb = CsConstantBuffer_.Get();
    Context_->CSSetConstantBuffers(0, 1, &csCb);
    ID3D11ShaderResourceView* csSrv = CsSrv0_.Get();
    Context_->CSSetShaderResources(0, 1, &csSrv);
    ID3D11UnorderedAccessView* csUavs[kCapturedCsUavSlots];
    for (std::size_t i = 0; i < kCapturedCsUavSlots; ++i)
    {
        csUavs[i] = CsUavs_[i].Get();
    }
    Context_->CSSetUnorderedAccessViews(0, static_cast<UINT>(kCapturedCsUavSlots), csUavs, nullptr);

    Context_->VSSetShader(VertexShader_.Get(), nullptr, 0);
    Context_->PSSetShader(PixelShader_.Get(), nullptr, 0);
    ID3D11Buffer* vsCb = VsConstantBuffer_.Get();
    Context_->VSSetConstantBuffers(0, 1, &vsCb);
    ID3D11Buffer* psCb = PsConstantBuffer_.Get();
    Context_->PSSetConstantBuffers(0, 1, &psCb);
    ID3D11SamplerState* psSampler0 = PsSampler0_.Get();
    Context_->PSSetSamplers(0, 1, &psSampler0);

    ID3D11RenderTargetView* nullRtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    Context_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, nullRtvs, nullptr);

    ID3D11ShaderResourceView* vsSrvs[kCapturedSrvSlots];
    ID3D11ShaderResourceView* psSrvs[kCapturedSrvSlots];
    for (std::size_t i = 0; i < kCapturedSrvSlots; ++i)
    {
        vsSrvs[i] = VsSrvs_[i].Get();
        psSrvs[i] = PsSrvs_[i].Get();
    }
    Context_->VSSetShaderResources(0, static_cast<UINT>(kCapturedSrvSlots), vsSrvs);
    Context_->PSSetShaderResources(0, static_cast<UINT>(kCapturedSrvSlots), psSrvs);

    Context_->OMSetBlendState(BlendState_.Get(), BlendFactor_, SampleMask_);
    Context_->OMSetDepthStencilState(DepthStencilState_.Get(), StencilRef_);
    Context_->RSSetState(RasterizerState_.Get());
    Context_->RSSetViewports(ViewportCount_, Viewports_.data());

    ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
    for (std::size_t i = 0; i < Rtvs_.size(); ++i)
    {
        rtvs[i] = Rtvs_[i].Get();
    }
    Context_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtvs, Dsv_.Get());

    Rtvs_.fill(Microsoft::WRL::ComPtr<ID3D11RenderTargetView>{});
    Dsv_.Reset();
    BlendState_.Reset();
    DepthStencilState_.Reset();
    RasterizerState_.Reset();
    VertexShader_.Reset();
    PixelShader_.Reset();
    VsConstantBuffer_.Reset();
    PsConstantBuffer_.Reset();
    PsSampler0_.Reset();
    VsSrvs_.fill(Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>{});
    PsSrvs_.fill(Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>{});
    ComputeShader_.Reset();
    CsConstantBuffer_.Reset();
    CsSrv0_.Reset();
    CsUavs_.fill(Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView>{});
    InputLayout_.Reset();
    VertexBuffer0_.Reset();
    IndexBuffer_.Reset();
    Context_ = nullptr;
}
}
