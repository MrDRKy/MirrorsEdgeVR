#pragma once
// Руки поверх кадра игры: хост рисует простые «перчатки» (коробки) прямо в swapchain-изображение глаза после копирования кадра игры.
// Позы рук — свежие контроллеры в STAGE, вид — поза/FOV, с которыми игра отрисовала этот кадр (compositor переносит слой по тем же осям),
// поэтому руки лежат в той же системе, что и мир, без задержки игры. Глубины игры у хоста нет: руки рисуются поверх мира,
// отсечение только между собой. Модель: ладонь, пальцы (раскрыты/сжаты по grip), большой палец, предплечье.
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "../core/mevr_math.hpp"
#include "../src/shared/skate/board/out/board_mesh.hpp"

namespace mevr {
struct HandDraw { bool valid = false; Pose grip; Vec3 aim{0, 0, -1}; float closed = 0; };
struct BoardDraw { bool valid = false; Vec3 p, f{0, 0, -1}, u{0, 1, 0}, r{1, 0, 0}; };   // поза доски (STAGE): нос f, верх u, право r
struct EyeDraw { Pose pose; float left = -0.8f, right = 0.8f, up = 0.8f, down = -0.8f; };   // углы в радианах, как XrFovf

struct Mat4 { float m[4][4]; };
inline Mat4 MIdent() { Mat4 r{}; for (int i = 0; i < 4; ++i) r.m[i][i] = 1; return r; }
inline Mat4 MMul(const Mat4& a, const Mat4& b) {   // строковые векторы: сначала a, потом b
    Mat4 r{}; for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { float s = 0; for (int k = 0; k < 4; ++k) s += a.m[i][k] * b.m[k][j]; r.m[i][j] = s; } return r;
}
inline float HDot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 HCross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 HNorm(Vec3 a, Vec3 fb) { const float n = std::sqrt(HDot(a, a)); return n > 1e-6f ? Vec3{a.x / n, a.y / n, a.z / n} : fb; }
// Локальный бокс (центр c, размер s) в системе руки: оси r (вправо), u (вверх), b (назад = -вперёд), позиция p.
inline Mat4 BoxWorld(Vec3 r, Vec3 u, Vec3 b, Vec3 p, Vec3 c, Vec3 s) {
    Mat4 m = MIdent();
    m.m[0][0] = r.x * s.x; m.m[0][1] = r.y * s.x; m.m[0][2] = r.z * s.x;
    m.m[1][0] = u.x * s.y; m.m[1][1] = u.y * s.y; m.m[1][2] = u.z * s.y;
    m.m[2][0] = b.x * s.z; m.m[2][1] = b.y * s.z; m.m[2][2] = b.z * s.z;
    m.m[3][0] = p.x + r.x * c.x + u.x * c.y + b.x * c.z; m.m[3][1] = p.y + r.y * c.x + u.y * c.y + b.y * c.z; m.m[3][2] = p.z + r.z * c.x + u.z * c.y + b.z * c.z;
    return m;
}
inline Mat4 ViewMatrix(const Pose& eye) {   // мир (STAGE) -> глаз
    const Vec3 ax = Rotate(eye.q, Vec3{1, 0, 0}), ay = Rotate(eye.q, Vec3{0, 1, 0}), az = Rotate(eye.q, Vec3{0, 0, 1});
    Mat4 v = MIdent();
    v.m[0][0] = ax.x; v.m[1][0] = ax.y; v.m[2][0] = ax.z; v.m[3][0] = -HDot(eye.p, ax);
    v.m[0][1] = ay.x; v.m[1][1] = ay.y; v.m[2][1] = ay.z; v.m[3][1] = -HDot(eye.p, ay);
    v.m[0][2] = az.x; v.m[1][2] = az.y; v.m[2][2] = az.z; v.m[3][2] = -HDot(eye.p, az);
    return v;
}
inline Mat4 ProjMatrix(float l, float r, float u, float d, float nearZ = 0.03f, float farZ = 20.f) {   // OpenXR fov, правая система, глубина D3D 0..1
    const float tl = std::tan(l), tr = std::tan(r), tu = std::tan(u), td = std::tan(d), w = tr - tl, h = tu - td;
    Mat4 p{};
    p.m[0][0] = 2.f / w; p.m[1][1] = 2.f / h;
    p.m[2][0] = (tr + tl) / w; p.m[2][1] = (tu + td) / h; p.m[2][2] = farZ / (nearZ - farZ); p.m[2][3] = -1.f;
    p.m[3][2] = nearZ * farZ / (nearZ - farZ);
    return p;
}
// Проекция точки мира в NDC (для тестов и диагностики): false если за камерой.
inline bool ProjectPoint(const EyeDraw& e, Vec3 w, float* nx, float* ny) {
    const Mat4 mvp = MMul(ViewMatrix(e.pose), ProjMatrix(e.left, e.right, e.up, e.down));
    float c[4]; const float in[4] = {w.x, w.y, w.z, 1};
    for (int j = 0; j < 4; ++j) { c[j] = 0; for (int k = 0; k < 4; ++k) c[j] += in[k] * mvp.m[k][j]; }
    if (c[3] <= 1e-6f) return false;
    *nx = c[0] / c[3]; *ny = c[1] / c[3]; return true;
}

class HandsOverlay {
public:
    bool ready() const { return ready_; }
    bool Init(ID3D11Device* dev) {
        static const char* kHlsl =
            "cbuffer CB : register(b0) { row_major float4x4 mvp; row_major float4x4 world; float4 color; float4 light; };\n"
            "struct VI { float3 p : POSITION; float3 n : NORMAL; };\n"
            "struct VO { float4 p : SV_Position; float3 n : TEXCOORD0; };\n"
            "VO vs(VI i) { VO o; o.p = mul(float4(i.p, 1), mvp); o.n = mul(i.n, (float3x3)world); return o; }\n"
            "float4 ps(VO i) : SV_Target { float3 n = normalize(i.n); float l = 0.40 + 0.60 * saturate(dot(n, normalize(light.xyz))); return float4(color.rgb * l, 1); }\n";
        Microsoft::WRL::ComPtr<ID3DBlob> vsb, psb, err;
        if (FAILED(D3DCompile(kHlsl, strlen(kHlsl), nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vsb, &err))) return false;
        if (FAILED(D3DCompile(kHlsl, strlen(kHlsl), nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &psb, &err))) return false;
        if (FAILED(dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs_))) return false;
        if (FAILED(dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &ps_))) return false;
        const D3D11_INPUT_ELEMENT_DESC il[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        if (FAILED(dev->CreateInputLayout(il, 2, vsb->GetBufferPointer(), vsb->GetBufferSize(), &layout_))) return false;
        float vtx[24 * 6]; uint16_t idx[36]; int vi = 0, ii = 0;
        const float nrm[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (int f = 0; f < 6; ++f) {
            const float* n = nrm[f]; float t1[3], t2[3];   // две оси грани
            if (n[0] != 0) { t1[0] = 0; t1[1] = 1; t1[2] = 0; t2[0] = 0; t2[1] = 0; t2[2] = 1; }
            else if (n[1] != 0) { t1[0] = 1; t1[1] = 0; t1[2] = 0; t2[0] = 0; t2[1] = 0; t2[2] = 1; }
            else { t1[0] = 1; t1[1] = 0; t1[2] = 0; t2[0] = 0; t2[1] = 1; t2[2] = 0; }
            const int base = vi / 6;
            for (int c = 0; c < 4; ++c) {
                const float a = (c & 1) ? 0.5f : -0.5f, b = (c & 2) ? 0.5f : -0.5f;
                for (int k = 0; k < 3; ++k) vtx[vi++] = n[k] * 0.5f + t1[k] * a + t2[k] * b;
                for (int k = 0; k < 3; ++k) vtx[vi++] = n[k];
            }
            idx[ii++] = base; idx[ii++] = base + 1; idx[ii++] = base + 2; idx[ii++] = base + 1; idx[ii++] = base + 3; idx[ii++] = base + 2;
        }
        D3D11_BUFFER_DESC bd{}; D3D11_SUBRESOURCE_DATA sd{};
        bd.ByteWidth = sizeof vtx; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; sd.pSysMem = vtx; if (FAILED(dev->CreateBuffer(&bd, &sd, &vb_))) return false;
        bd.ByteWidth = sizeof idx; bd.BindFlags = D3D11_BIND_INDEX_BUFFER; sd.pSysMem = idx; if (FAILED(dev->CreateBuffer(&bd, &sd, &ib_))) return false;
        bd.ByteWidth = sizeof(Cb); bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; if (FAILED(dev->CreateBuffer(&bd, nullptr, &cb_))) return false;
        D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE; if (FAILED(dev->CreateRasterizerState(&rd, &rs_))) return false;
        D3D11_DEPTH_STENCIL_DESC dd{}; dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dd.DepthFunc = D3D11_COMPARISON_LESS; if (FAILED(dev->CreateDepthStencilState(&dd, &dss_))) return false;
        boardReady_ = true;   // меш доски: по буферу на материал
        for (int i = 0; i < kBoardPartCount && boardReady_; ++i) {
            D3D11_BUFFER_DESC b2{}; D3D11_SUBRESOURCE_DATA s2{};
            b2.ByteWidth = kBoardParts[i].nv * 24; b2.BindFlags = D3D11_BIND_VERTEX_BUFFER; s2.pSysMem = kBoardParts[i].v; if (FAILED(dev->CreateBuffer(&b2, &s2, &boardVb_[i]))) boardReady_ = false;
            b2.ByteWidth = kBoardParts[i].ni * 2; b2.BindFlags = D3D11_BIND_INDEX_BUFFER; s2.pSysMem = kBoardParts[i].i; if (FAILED(dev->CreateBuffer(&b2, &s2, &boardIb_[i]))) boardReady_ = false;
        }
        ready_ = true; return true;
    }
    // Рисует руки в texture (формат fmt, размер w×h). Состояние контекста затирается (хост пользуется им только для копирования).
    bool Draw(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11Texture2D* tex, DXGI_FORMAT fmt, uint32_t w, uint32_t h, const EyeDraw& eye, const HandDraw hands[2], const BoardDraw* board = nullptr) {
        if (!ready_ || !tex) return false;
        const bool boardOn = board && board->valid;
        if (!hands[0].valid && !hands[1].valid && !boardOn) return true;
        if (!EnsureDepth(dev, w, h)) return false;
        D3D11_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = fmt; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv; if (FAILED(dev->CreateRenderTargetView(tex, &rv, &rtv))) return false;
        ID3D11RenderTargetView* rt[1] = {rtv.Get()};
        ctx->OMSetRenderTargets(1, rt, dsv_.Get()); ctx->ClearDepthStencilView(dsv_.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
        D3D11_VIEWPORT vp{0, 0, (float)w, (float)h, 0, 1}; ctx->RSSetViewports(1, &vp);
        ctx->RSSetState(rs_.Get()); ctx->OMSetDepthStencilState(dss_.Get(), 0);
        ctx->IASetInputLayout(layout_.Get()); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        vbDefault_ = vb_.Get(); const UINT stride = 24, off = 0; ID3D11Buffer* vbs[1] = {vb_.Get()}; ctx->IASetVertexBuffers(0, 1, vbs, &stride, &off); ctx->IASetIndexBuffer(ib_.Get(), DXGI_FORMAT_R16_UINT, 0);
        ctx->VSSetShader(vs_.Get(), nullptr, 0); ctx->PSSetShader(ps_.Get(), nullptr, 0);
        ID3D11Buffer* cbs[1] = {cb_.Get()}; ctx->VSSetConstantBuffers(0, 1, cbs); ctx->PSSetConstantBuffers(0, 1, cbs);
        const Mat4 vp4 = MMul(ViewMatrix(eye.pose), ProjMatrix(eye.left, eye.right, eye.up, eye.down));
        for (int hd = 0; hd < 2; ++hd) if (hands[hd].valid) DrawHand(ctx, vp4, hands[hd], hd == 0 ? -1.f : 1.f);
        if (boardOn) DrawBoard(ctx, vp4, *board);
        ID3D11RenderTargetView* none[1] = {nullptr}; ctx->OMSetRenderTargets(1, none, nullptr);
        return true;
    }
    static void HandAxes(const HandDraw& hd, Vec3* r, Vec3* u, Vec3* b) {   // вперёд — по aim (куда указывает контроллер), верх — к мировому «вверх»
        const Vec3 f = HNorm(hd.aim, Vec3{0, 0, -1});
        Vec3 right = HCross(f, Vec3{0, 1, 0});
        if (HDot(right, right) < 1e-4f) right = Vec3{1, 0, 0};
        right = HNorm(right, Vec3{1, 0, 0});
        const Vec3 up = HNorm(HCross(right, f), Vec3{0, 1, 0});
        *r = right; *u = up; *b = Vec3{-f.x, -f.y, -f.z};
    }
    float off[3] = {0, 0, 0};   // сдвиг кисти в её осях (вправо, вверх, назад), м; для левой руки X зеркалится
    float rot[3] = {0, 0, 0};   // доворот кисти, рад: вокруг своих осей X (наклон), Y (рыскание), Z (крен); для левой Y и Z зеркалятся
private:
    struct Cb { Mat4 mvp, world; float color[4], light[4]; };
    void DrawBox(ID3D11DeviceContext* ctx, const Mat4& vp4, const Mat4& world, float cr, float cg, float cb) {
        Cb c; c.world = world; c.mvp = MMul(world, vp4); c.color[0] = cr; c.color[1] = cg; c.color[2] = cb; c.color[3] = 1; c.light[0] = 0.4f; c.light[1] = 0.8f; c.light[2] = 0.3f; c.light[3] = 0;
        ctx->UpdateSubresource(cb_.Get(), 0, nullptr, &c, 0, 0);
        ctx->DrawIndexed(36, 0, 0);
    }
    void DrawBoard(ID3D11DeviceContext* ctx, const Mat4& vp4, const BoardDraw& bd) {   // меш доски (toolkit/skate/board): оси r (вправо), u (вверх), b (назад = −нос)
        if (!boardReady_) return;
        const Mat4 world = BoxWorld(bd.r, bd.u, Vec3{-bd.f.x, -bd.f.y, -bd.f.z}, bd.p, Vec3{0, 0, 0}, Vec3{1, 1, 1});
        const UINT stride = 24, off = 0;
        for (int i = 0; i < kBoardPartCount; ++i) {
            ID3D11Buffer* vbs[1] = {boardVb_[i].Get()}; ctx->IASetVertexBuffers(0, 1, vbs, &stride, &off); ctx->IASetIndexBuffer(boardIb_[i].Get(), DXGI_FORMAT_R16_UINT, 0);
            Cb c; c.world = world; c.mvp = MMul(world, vp4); c.color[0] = kBoardParts[i].color[0]; c.color[1] = kBoardParts[i].color[1]; c.color[2] = kBoardParts[i].color[2]; c.color[3] = 1;
            c.light[0] = 0.4f; c.light[1] = 0.8f; c.light[2] = 0.3f; c.light[3] = 0;
            ctx->UpdateSubresource(cb_.Get(), 0, nullptr, &c, 0, 0);
            ctx->DrawIndexed(kBoardParts[i].ni, 0, 0);
        }
        ctx->IASetVertexBuffers(0, 1, &vbDefault_, &stride, &off); ctx->IASetIndexBuffer(ib_.Get(), DXGI_FORMAT_R16_UINT, 0);   // вернуть куб для рук
    }
    void DrawHand(ID3D11DeviceContext* ctx, const Mat4& vp4, const HandDraw& hd, float side) {   // side: -1 левая, +1 правая (палец на стороне тела)
        // пальцы — вдоль луча контроллера (aim), тыл кисти — наружу (±X grip), большой палец — в сторону «верха» контроллера (+Y grip): крен кисти = крен контроллера
        const Vec3 f = HNorm(hd.aim, Vec3{0, 0, -1});
        auto ortho = [&](Vec3 v, Vec3 fb) { const float d = HDot(v, f); Vec3 w{v.x - f.x * d, v.y - f.y * d, v.z - f.z * d}; return HDot(w, w) < 1e-4f ? fb : HNorm(w, fb); };
        const Vec3 gx = Rotate(hd.grip.q, Vec3{1, 0, 0}), gy = Rotate(hd.grip.q, Vec3{0, 1, 0});
        const Vec3 u = ortho(Vec3{gx.x * side, gx.y * side, gx.z * side}, Vec3{0, 1, 0}), t = ortho(gy, Vec3{1, 0, 0});
        const Vec3 b{-f.x, -f.y, -f.z}, r = HNorm(HCross(u, b), Vec3{1, 0, 0});
        float thumb = HDot(t, r) >= 0 ? 1.f : -1.f;
        // доворот: R = Rz(крен)·Ry(рыскание)·Rx(наклон) в осях кисти (X вправо, Y вверх, Z назад)
        const float ax = rot[0], ay = rot[1] * side, az = rot[2] * side;
        const float cx = std::cos(ax), sx = std::sin(ax), cy = std::cos(ay), sy = std::sin(ay), cz = std::cos(az), sz = std::sin(az);
        auto rotL = [&](float x, float y, float z, float* o) {
            float y1 = y * cx - z * sx, z1 = y * sx + z * cx, x1 = x;                // Rx
            float x2 = x1 * cy + z1 * sy, z2 = -x1 * sy + z1 * cy, y2 = y1;           // Ry
            o[0] = x2 * cz - y2 * sz; o[1] = x2 * sz + y2 * cz; o[2] = z2; };         // Rz
        float lx[3], ly[3], lz[3]; rotL(1, 0, 0, lx); rotL(0, 1, 0, ly); rotL(0, 0, 1, lz);
        auto world = [&](const float* l) { return Vec3{r.x * l[0] + u.x * l[1] + b.x * l[2], r.y * l[0] + u.y * l[1] + b.y * l[2], r.z * l[0] + u.z * l[1] + b.z * l[2]}; };
        const Vec3 r2 = world(lx), u2 = world(ly), b2 = world(lz);
        const Vec3 p{hd.grip.p.x + r.x * off[0] * side + u.x * off[1] + b.x * off[2], hd.grip.p.y + r.y * off[0] * side + u.y * off[1] + b.y * off[2], hd.grip.p.z + r.z * off[0] * side + u.z * off[1] + b.z * off[2]}; const float k = hd.closed < 0 ? 0 : (hd.closed > 1 ? 1 : hd.closed);
        const float skin[3] = {0.86f, 0.64f, 0.52f}, sleeve[3] = {0.16f, 0.17f, 0.20f};
        DrawBox(ctx, vp4, BoxWorld(r2, u2, b2, p, Vec3{0, 0, 0.00f}, Vec3{0.085f, 0.028f, 0.095f}), skin[0], skin[1], skin[2]);   // ладонь
        const float fl = 0.085f - 0.04f * k;   // длина пальцев: раскрыты — прямые, сжаты — кулак
        DrawBox(ctx, vp4, BoxWorld(r2, u2, b2, p, Vec3{0, -0.020f * k, -0.0475f - fl * 0.5f}, Vec3{0.08f, 0.024f + 0.022f * k, fl}), skin[0] * 0.95f, skin[1] * 0.95f, skin[2] * 0.95f);
        DrawBox(ctx, vp4, BoxWorld(r2, u2, b2, p, Vec3{thumb * 0.050f, 0.004f, -0.02f - 0.02f * (1 - k)}, Vec3{0.026f, 0.024f, 0.06f}), skin[0] * 0.9f, skin[1] * 0.9f, skin[2] * 0.9f);   // большой палец
    }
    bool EnsureDepth(ID3D11Device* dev, uint32_t w, uint32_t h) {
        if (dsv_ && dw_ == w && dh_ == h) return true;
        dsv_.Reset(); dtex_.Reset();
        D3D11_TEXTURE2D_DESC td{}; td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_D32_FLOAT; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(dev->CreateTexture2D(&td, nullptr, &dtex_))) return false;
        if (FAILED(dev->CreateDepthStencilView(dtex_.Get(), nullptr, &dsv_))) return false;
        dw_ = w; dh_ = h; return true;
    }
    bool ready_ = false, boardReady_ = false; uint32_t dw_ = 0, dh_ = 0;
    Microsoft::WRL::ComPtr<ID3D11Buffer> boardVb_[kBoardPartCount], boardIb_[kBoardPartCount]; ID3D11Buffer* vbDefault_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_; Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_; Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vb_, ib_, cb_; Microsoft::WRL::ComPtr<ID3D11RasterizerState> rs_; Microsoft::WRL::ComPtr<ID3D11DepthStencilState> dss_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> dtex_; Microsoft::WRL::ComPtr<ID3D11DepthStencilView> dsv_;
};
}  // namespace mevr
