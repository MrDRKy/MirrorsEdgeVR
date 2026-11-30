#pragma once
// VR-меню поверх кадра: панель рисуется GDI в 32-бит битмап (текст, строки, кнопки), заливается в текстуру D3D11 и выводится
// полупрозрачным квадом в мире (STAGE) в swapchain-изображение глаза — тем же путём, что и кисти (hands_overlay.hpp). Модель — core/vr_menu.hpp.
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstring>
#include <string>
#include <vector>
#include "hands_overlay.hpp"
#include "../core/vr_menu.hpp"

namespace mevr {
inline std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); return w;
}
// Рисует меню в BGRA-буфер kW×kH (alpha проставляется: панель почти непрозрачная). hover — строка под указкой; cursor — точка указки (<0 — нет).
inline void RenderMenuBitmap(const VrMenu& m, const MenuHit& hover, float curX, float curY, std::vector<uint32_t>* out) {
    const int W = (int)VrMenu::kW, H = (int)VrMenu::kH;
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr; HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ old = SelectObject(dc, bmp);
    auto rect = [&](const MenuRect& r, COLORREF c) { HBRUSH b = CreateSolidBrush(c); RECT rr{(LONG)r.x, (LONG)r.y, (LONG)(r.x + r.w), (LONG)(r.y + r.h)}; FillRect(dc, &rr, b); DeleteObject(b); };
    rect({0, 0, VrMenu::kW, VrMenu::kH}, RGB(244, 244, 241));
    HFONT font = CreateFontW(29, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Arial");
    HFONT hintFont = CreateFontW(18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Arial");
    HFONT tabFont = CreateFontW(20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Arial");
    HGDIOBJ oldf = SelectObject(dc, font); SetBkMode(dc, TRANSPARENT);
    auto text = [&](const std::string& s, const MenuRect& r, COLORREF c, UINT fmt) { SetTextColor(dc, c); RECT rr{(LONG)r.x, (LONG)r.y, (LONG)(r.x + r.w), (LONG)(r.y + r.h)}; const std::wstring w = Utf8ToWide(s); DrawTextW(dc, w.c_str(), (int)w.size(), &rr, fmt | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX); };
    SelectObject(dc, tabFont);
    for (size_t i = 0; i < m.tabs.size(); ++i) {
        const bool act = (int)i == m.active, hov = hover.tab == (int)i && hover.item == -1;
        rect(m.TabRect((int)i), act ? RGB(228, 30, 36) : hov ? RGB(255, 255, 255) : RGB(222, 222, 218));
        text(m.tabs[i].name, m.TabRect((int)i), act ? RGB(255, 255, 255) : RGB(28, 28, 28), DT_CENTER | DT_END_ELLIPSIS);
    }
    SelectObject(dc, font);
    if (m.active >= 0 && m.active < (int)m.tabs.size()) {
        const auto& its = m.tabs[m.active].items;
        for (size_t i = 0; i < its.size(); ++i) {
            if (!m.RowVisible((int)i)) continue;
            const MenuItem& it = its[i]; const MenuRect row = m.RowRect((int)i);
            if(it.kind==MenuKind::Label){rect(row,RGB(222,222,218));MenuRect title=row;title.x+=14;title.w-=28;text(it.label,title,RGB(150,18,24),DT_LEFT);continue;}
            const bool hovRow = hover.tab == m.active && hover.item == (int)i;
            const COLORREF fg = it.enabled ? RGB(28, 28, 28) : RGB(160, 160, 156);
            rect(row, hovRow && it.kind != MenuKind::Stepper && it.enabled ? RGB(255, 226, 224) : RGB(255, 255, 255));
            MenuRect lab = row; lab.x += 14; lab.w -= it.kind == MenuKind::Stepper ? 2 * VrMenu::kBtnW + 190 + 40 : 130;
            if (it.hint.empty()) text(it.label, lab, fg, DT_LEFT | DT_END_ELLIPSIS);
            else {
                MenuRect title=lab; title.h=34; text(it.label,title,fg,DT_LEFT|DT_END_ELLIPSIS);
                MenuRect hint=lab; hint.y+=34; hint.h=26; SelectObject(dc,hintFont);
                text(it.hint,hint,RGB(80,80,80),DT_LEFT|DT_END_ELLIPSIS); SelectObject(dc,font);
            }
            if (it.kind == MenuKind::Stepper) {
                const bool hm = hovRow && hover.part == 1, hp = hovRow && hover.part == 2;
                rect(m.MinusRect((int)i), hm ? RGB(228, 30, 36) : RGB(222, 222, 218)); text(u8"−", m.MinusRect((int)i), hm ? RGB(255, 255, 255) : fg, DT_CENTER);
                rect(m.PlusRect((int)i), hp ? RGB(228, 30, 36) : RGB(222, 222, 218)); text("+", m.PlusRect((int)i), hp ? RGB(255, 255, 255) : fg, DT_CENTER);
                char b[48]; std::snprintf(b, sizeof b, it.step >= 1 ? "%.0f" : "%.2f", it.value);
                if(it.key=="host.cine_mode") {
                    const char* names[3]={u8"Установленно",u8"Комфорт",u8"Свободный"};
                    std::snprintf(b,sizeof b,"%s",names[std::clamp((int)it.value,0,2)]);
                }
                if(it.key=="wallRunMeHeight") {
                    if(it.value<=0) std::snprintf(b,sizeof b,u8"Старый");
                    else std::snprintf(b,sizeof b,u8"ME: %.2f",it.value);
                }
                text(b, m.ValueRect((int)i), std::fabs(it.value - it.def) < 1e-9 ? fg : RGB(228, 30, 36), DT_CENTER);
            } else if (it.kind == MenuKind::Toggle) {
                const MenuRect sw{row.x + row.w - 130, row.y + 8, 112, row.h - 16};
                rect(sw, it.value > 0.5 ? RGB(228, 30, 36) : RGB(210, 210, 206)); text(it.value > 0.5 ? u8"ВКЛ" : u8"ВЫКЛ", sw, it.value > 0.5 ? RGB(255,255,255) : RGB(28,28,28), DT_CENTER);
            }
        }
    }
    if (m.focus >= -1) {   // рамка фокуса навигации стиком
        MenuRect fr = m.focus == -1 ? m.TabRect(m.active) : (m.RowVisible(m.focus) ? m.RowRect(m.focus) : MenuRect{});
        if (fr.w > 0) { const COLORREF c = RGB(20, 20, 20); rect({fr.x - 3, fr.y - 3, fr.w + 6, 3}, c); rect({fr.x - 3, fr.y + fr.h, fr.w + 6, 3}, c); rect({fr.x - 3, fr.y, 3, fr.h}, c); rect({fr.x + fr.w, fr.y, 3, fr.h}, c); }
    }
    {
        rect({VrMenu::kPad, 640, VrMenu::kW - 2 * VrMenu::kPad, 58}, RGB(232,232,228));
        SelectObject(dc, hintFont); SetTextColor(dc, RGB(50,50,48));
        std::string hint = u8"Наведите указку на настройку, чтобы увидеть описание.";
        if (hover.tab == m.active && hover.item >= 0 && hover.item < m.Rows()) {
            const auto& item = m.tabs[m.active].items[hover.item];
            hint = item.hint.empty() ? item.label : item.hint;
        }
        const std::wstring w = Utf8ToWide(hint);
        RECT rr{(LONG)VrMenu::kPad+12, 646, (LONG)(VrMenu::kW-VrMenu::kPad-12), 694};
        DrawTextW(dc, w.c_str(), (int)w.size(), &rr, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, font);
    }
    if (m.MaxScroll() > 0) {   // полоса прокрутки справа
        const float top = VrMenu::kRow0, hgt = VrMenu::kRowsVisible * VrMenu::kRowH, n = (float)m.tabs[m.active].items.size();
        rect({VrMenu::kW - 14, top, 8, hgt}, RGB(222, 222, 218));
        rect({VrMenu::kW - 14, top + hgt * m.Scroll() / n, 8, hgt * VrMenu::kRowsVisible / n}, RGB(228, 30, 36));
        SelectObject(dc, tabFont);
        const bool canUp = m.Scroll() > 0, canDown = m.Scroll() < m.MaxScroll();
        rect(m.PageUpRect(), canUp ? RGB(222,222,218) : RGB(235,235,232));
        rect(m.PageDownRect(), canDown ? RGB(222,222,218) : RGB(235,235,232));
        text(u8"▲ Назад", m.PageUpRect(), canUp ? RGB(28,28,28) : RGB(150,150,146), DT_CENTER);
        text(u8"Далее ▼", m.PageDownRect(), canDown ? RGB(28,28,28) : RGB(150,150,146), DT_CENTER);
        SelectObject(dc, font);
    }
    if (m.active >= 0 && m.active < (int)m.tabs.size()) {
        SelectObject(dc, hintFont);
        const int n = m.Rows(), first = n ? m.Scroll() + 1 : 0, last = std::min(n, m.Scroll() + VrMenu::kRowsVisible);
        const std::string status = u8"НАСТРОЙКИ РАЗРАБОТЧИКА  ·  " + m.tabs[m.active].name + "  ·  " + std::to_string(first) + "–" + std::to_string(last) + " / " + std::to_string(n);
        text(status, {150, 714, 724, 20}, RGB(65,65,62), DT_CENTER | DT_END_ELLIPSIS);
        text(u8"Стик или хват + движение — прокрутка  ·  Курок — выбрать", {150, 734, 724, 20}, RGB(95,95,90), DT_CENTER | DT_END_ELLIPSIS);
    }
    SelectObject(dc, oldf); DeleteObject(font); DeleteObject(hintFont); DeleteObject(tabFont);
    GdiFlush();
    out->assign((uint32_t*)bits, (uint32_t*)bits + (size_t)W * H);
    for (uint32_t& p : *out) p = (p & 0x00FFFFFFu) | 0xEE000000u;   // панель почти непрозрачная
    if (curX >= 0) {   // курсор указки: кольцо
        const int cx = (int)curX, cy = (int)curY;
        for (int dy = -11; dy <= 11; ++dy) for (int dx = -11; dx <= 11; ++dx) {
            const int d2 = dx * dx + dy * dy; const int x = cx + dx, y = cy + dy;
            if (x < 0 || y < 0 || x >= W || y >= H) continue;
            if (d2 <= 121 && d2 >= 49) (*out)[(size_t)y * W + x] = 0xFFFFE070u;
            else if (d2 < 49) (*out)[(size_t)y * W + x] = 0xFFFFFFFFu;
        }
    }
    SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc);
}

class MenuOverlay {
public:
    bool ready() const { return ready_; }
    bool Init(ID3D11Device* dev) {
        static const char* kHlsl =
            "cbuffer CB : register(b0) { row_major float4x4 mvp; };\n"
            "Texture2D tx : register(t0); SamplerState sm : register(s0);\n"
            "struct VI { float2 p : POSITION; float2 t : TEXCOORD0; };\n"
            "struct VO { float4 p : SV_Position; float2 t : TEXCOORD0; };\n"
            "VO vs(VI i) { VO o; o.p = mul(float4(i.p, 0, 1), mvp); o.t = i.t; return o; }\n"
            "float4 ps(VO i) : SV_Target { return tx.Sample(sm, i.t); }\n";
        Microsoft::WRL::ComPtr<ID3DBlob> vsb, psb, err;
        if (FAILED(D3DCompile(kHlsl, strlen(kHlsl), nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vsb, &err))) return false;
        if (FAILED(D3DCompile(kHlsl, strlen(kHlsl), nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &psb, &err))) return false;
        if (FAILED(dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs_))) return false;
        if (FAILED(dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &ps_))) return false;
        const D3D11_INPUT_ELEMENT_DESC il[] = {{"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        if (FAILED(dev->CreateInputLayout(il, 2, vsb->GetBufferPointer(), vsb->GetBufferSize(), &layout_))) return false;
        const float q[4][4] = {{-0.5f, 0.5f, 0, 0}, {0.5f, 0.5f, 1, 0}, {-0.5f, -0.5f, 0, 1}, {0.5f, -0.5f, 1, 1}};   // полоса из 2 треугольников (x, y в долях панели; u, v)
        D3D11_BUFFER_DESC bd{}; D3D11_SUBRESOURCE_DATA sd{};
        bd.ByteWidth = sizeof q; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; sd.pSysMem = q; if (FAILED(dev->CreateBuffer(&bd, &sd, &vb_))) return false;
        bd.ByteWidth = sizeof(Mat4); bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; if (FAILED(dev->CreateBuffer(&bd, nullptr, &cb_))) return false;
        D3D11_TEXTURE2D_DESC td{}; td.Width = (UINT)VrMenu::kW; td.Height = (UINT)VrMenu::kH; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE; td.Usage = D3D11_USAGE_DEFAULT;
        if (FAILED(dev->CreateTexture2D(&td, nullptr, &tex_))) return false;
        if (FAILED(dev->CreateShaderResourceView(tex_.Get(), nullptr, &srv_))) return false;
        D3D11_SAMPLER_DESC sdsc{}; sdsc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sdsc.AddressU = sdsc.AddressV = sdsc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; if (FAILED(dev->CreateSamplerState(&sdsc, &smp_))) return false;
        D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE; if (FAILED(dev->CreateRasterizerState(&rd, &rs_))) return false;
        D3D11_DEPTH_STENCIL_DESC dd{}; dd.DepthEnable = FALSE; if (FAILED(dev->CreateDepthStencilState(&dd, &dss_))) return false;
        D3D11_BLEND_DESC bl{}; bl.RenderTarget[0].BlendEnable = TRUE; bl.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA; bl.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA; bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO; bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD; bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(dev->CreateBlendState(&bl, &blend_))) return false;
        ready_ = true; return true;
    }
    void Upload(ID3D11DeviceContext* ctx, const std::vector<uint32_t>& px) { ctx->UpdateSubresource(tex_.Get(), 0, nullptr, px.data(), (UINT)VrMenu::kW * 4, 0); }
    bool Draw(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11Texture2D* target, DXGI_FORMAT fmt, uint32_t w, uint32_t h, const EyeDraw& eye, const MenuPanel& panel) {
        if (!ready_ || !target) return false;
        D3D11_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = fmt; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv; if (FAILED(dev->CreateRenderTargetView(target, &rv, &rtv))) return false;
        ID3D11RenderTargetView* rt[1] = {rtv.Get()}; ctx->OMSetRenderTargets(1, rt, nullptr);
        D3D11_VIEWPORT vp{0, 0, (float)w, (float)h, 0, 1}; ctx->RSSetViewports(1, &vp);
        ctx->RSSetState(rs_.Get()); ctx->OMSetDepthStencilState(dss_.Get(), 0); const float bf[4] = {0, 0, 0, 0}; ctx->OMSetBlendState(blend_.Get(), bf, 0xFFFFFFFF);
        ctx->IASetInputLayout(layout_.Get()); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        const UINT stride = 16, off = 0; ID3D11Buffer* vbs[1] = {vb_.Get()}; ctx->IASetVertexBuffers(0, 1, vbs, &stride, &off);
        ctx->VSSetShader(vs_.Get(), nullptr, 0); ctx->PSSetShader(ps_.Get(), nullptr, 0);
        ID3D11Buffer* cbs[1] = {cb_.Get()}; ctx->VSSetConstantBuffers(0, 1, cbs);
        ID3D11ShaderResourceView* sv[1] = {srv_.Get()}; ctx->PSSetShaderResources(0, 1, sv); ID3D11SamplerState* ss[1] = {smp_.Get()}; ctx->PSSetSamplers(0, 1, ss);
        // мир: x/y квада ∈ [-0.5, 0.5] -> панель (ширина W, высота H), оси right/up, центр c
        const float H = panel.Height();
        Mat4 world = MIdent();
        world.m[0][0] = panel.right.x * panel.width; world.m[0][1] = panel.right.y * panel.width; world.m[0][2] = panel.right.z * panel.width;
        world.m[1][0] = panel.up.x * H; world.m[1][1] = panel.up.y * H; world.m[1][2] = panel.up.z * H;
        world.m[3][0] = panel.c.x; world.m[3][1] = panel.c.y; world.m[3][2] = panel.c.z;
        const Mat4 mvp = MMul(MMul(world, ViewMatrix(eye.pose)), ProjMatrix(eye.left, eye.right, eye.up, eye.down));
        ctx->UpdateSubresource(cb_.Get(), 0, nullptr, &mvp, 0, 0);
        ctx->Draw(4, 0);
        ID3D11RenderTargetView* none[1] = {nullptr}; ctx->OMSetRenderTargets(1, none, nullptr);
        ID3D11ShaderResourceView* nsv[1] = {nullptr}; ctx->PSSetShaderResources(0, 1, nsv);
        ctx->OMSetBlendState(nullptr, bf, 0xFFFFFFFF);
        return true;
    }
private:
    bool ready_ = false;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_; Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_; Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vb_, cb_; Microsoft::WRL::ComPtr<ID3D11Texture2D> tex_; Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> smp_; Microsoft::WRL::ComPtr<ID3D11RasterizerState> rs_; Microsoft::WRL::ComPtr<ID3D11DepthStencilState> dss_; Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
};
}  // namespace mevr
