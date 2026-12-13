#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "glyphs.h"

#define ATLAS 2048
#define MIPS 12
#define MIP_BYTES 5592432u /* BC3, 2048 x 2048 with its whole mip chain */

/* Where each atlas is in GAME.DAT of game build 11152800: offset, packed size, unpacked size. The
 * unpacked file must carry the expected name, so another build falls back to the drawn buttons. */
static const struct {
    uint32_t offset, packed, size;
    const char *name;
} source[FAMILIES + 2] = {
    {158166289u, 484741u, 5592806u, "prompts/xone/xbox_dx11"},
    {158651030u, 542611u, 5592802u, "prompts/ps4/ps4_dx11"},
    {159590684u, 497130u, 5592802u, "prompts/ps5/ps5_dx11"},
    {159193641u, 397043u, 5592826u, "prompts/switchPro/switchPro_dx11"},
    {227514723u, 156924u, 5592798u, "prompts/pc/pc_dx11"}, /* SHEET_KEYS */
    {155785296u, 796876u, 1037192u, "Saving Loading/Textures/SplashScreen_dx11"},
};
#define ART (FAMILIES + 1)
#define ART_BYTES 1036800u /* BC1, 1920 x 1080, one level */

static uint8_t *pixels[FAMILIES + 2]; /* the mip chain of each atlas, and the art */

/* Dark letters for the blank key, rendered once with the system font: 64-pixel cells in one row. */
#define CELL 64
static uint8_t letters[CELL * CELL * LETTERS * 4];
static void render_letters(void) {
    static const char *text[LETTERS] = {"F", "5", "8", "2", "0"};
    BITMAPINFO info = {{sizeof(BITMAPINFOHEADER), CELL, -CELL, 1, 32, BI_RGB, 0, 0, 0, 0, 0}, {{0}}};
    void *bits = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    HFONT big = CreateFontA(-38, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Arial");
    HFONT small = CreateFontA(-14, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Arial");
    if (!dc || !bitmap || !big || !small)
        return;
    SelectObject(dc, bitmap);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    for (int i = 0; i < LETTERS; i++) {
        memset(bits, 0, CELL * CELL * 4);
        RECT all = {0, 0, CELL, CELL};
        if (i != LETTER_F) { /* a number-pad key says so */
            RECT top = {0, 6, CELL, 24}, rest = {0, 16, CELL, CELL};
            SelectObject(dc, small);
            DrawTextA(dc, "NUM", -1, &top, DT_CENTER | DT_SINGLELINE);
            all = rest;
        }
        SelectObject(dc, big);
        DrawTextA(dc, text[i], -1, &all, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        GdiFlush();
        for (int y = 0; y < CELL; y++)
            for (int x = 0; x < CELL; x++) {
                uint8_t *to = letters + ((size_t)y * CELL * LETTERS + i * CELL + x) * 4;
                to[0] = 10, to[1] = 20, to[2] = 45; /* ink; how white GDI drew it becomes the opacity */
                to[3] = ((uint8_t *)bits)[((size_t)y * CELL + x) * 4];
            }
    }
    DeleteObject(big);
    DeleteObject(small);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

typedef long long (*oodle_fn)(const void *, long long, void *, long long, int, int, int, void *, long long,
                              void *, void *, void *, long long, int);

static uint8_t *unpack(int family) {
    HMODULE oodle = GetModuleHandleA("oo2core_8_win64.dll");
    oodle_fn decompress = oodle ? (oodle_fn)(void *)GetProcAddress(oodle, "OodleLZ_Decompress") : NULL;
    FILE *f = decompress ? fopen("GAME.DAT", "rb") : NULL;
    if (!f)
        return NULL;
    uint32_t packed = source[family].packed, size = source[family].size;
    size_t wanted = family == ART ? ART_BYTES : MIP_BYTES;
    uint8_t *in = malloc(packed), *out = malloc(size), *result = NULL;
    size_t at = 0, done = 0;
    if (in && out && !_fseeki64(f, source[family].offset, SEEK_SET) && fread(in, 1, packed, f) == packed) {
        while (at + 12 <= packed && !memcmp(in + at, "OODL", 4)) {
            uint32_t z, u;
            memcpy(&z, in + at + 4, 4);
            memcpy(&u, in + at + 8, 4);
            at += 12;
            if (z > packed - at || u > size - done)
                break;
            if (z == u)
                memcpy(out + done, in + at, u);
            else if (decompress(in + at, z, out + done, u, 1, 0, 0, NULL, 0, NULL, NULL, NULL, 0, 3) != u)
                break;
            at += z;
            done += u;
        }
    }
    if (done == size && size > wanted) {
        size_t n = strlen(source[family].name), header = size - wanted;
        for (size_t i = 0; i + n <= header; i++)
            if (!memcmp(out + i, source[family].name, n)) {
                result = malloc(wanted);
                if (result)
                    memcpy(result, out + header, wanted);
                break;
            }
    }
    free(in);
    free(out);
    fclose(f);
    return result;
}

/* ---- what to draw: written by the pad thread, read by the render thread ---- */
struct quad { float x, y, w, h, u, v, du, dv; int sheet; };
#define QUADS 12
static struct quad pending[QUADS], shown[QUADS];
static int pending_count, shown_count, shown_family;
static SRWLOCK lock = SRWLOCK_INIT;
static volatile LONG curtain;
void glyphs_curtain(int level) { curtain = level; }

void glyphs_clear(void) { pending_count = 0; }
/* x, y, w, h in screen pixels; u, v, du, dv as fractions of the sheet. */
static void add(int sheet, float x, float y, float w, float h, float u, float v, float du, float dv) {
    if (pending_count < QUADS)
        pending[pending_count++] = (struct quad){x, y, w, h, u, v, du, dv, sheet};
}
/* sheet -1: the controller family chosen when the list is published */
void glyphs_add(int column, int row, int x, int y, int size) {
    add(-1, x, y, size, size, column / 8.0f, row / 8.0f, 1 / 8.0f, 1 / 8.0f);
}
void glyphs_add_key(int letter, int x, int y, int size) {
    add(SHEET_KEYS, x, y, size, size, 5 / 8.0f, 3 / 8.0f, 1 / 8.0f, 1 / 8.0f);
    add(SHEET_LETTERS, x, y, size, size, (float)letter / LETTERS, 0, 1.0f / LETTERS, 1);
}
void glyphs_add_enter(int x, int y, int size) {
    add(SHEET_KEYS, x, y, size, size, 1152 / 2048.0f, 256 / 2048.0f, 1 / 8.0f, 1 / 8.0f);
}
void glyphs_add_backspace(int x, int y, int height) {
    add(SHEET_KEYS, x, y, height * 1.5f, height, 0, 0, 1.5f / 8, 1 / 8.0f);
}
int glyphs_have_keys(void) { return pixels[SHEET_KEYS] != NULL; }
void glyphs_publish(int family) {
    AcquireSRWLockExclusive(&lock);
    memcpy(shown, pending, sizeof pending);
    shown_count = pending_count;
    shown_family = family;
    ReleaseSRWLockExclusive(&lock);
}

/* ---- drawing ---- */
static const char shader[] =
    "cbuffer q : register(b0) { float4 rect; float4 uv; float4 tint; };"
    "Texture2D t : register(t0); SamplerState s : register(s0);"
    "struct v { float4 p : SV_Position; float2 uv : TEXCOORD; };"
    "v vs(uint i : SV_VertexID) { float2 c = float2(i & 1, i >> 1); v o;"
    "  o.p = float4((rect.x + c.x * rect.z) * 2 - 1, 1 - (rect.y + c.y * rect.w) * 2, 0, 1);"
    "  o.uv = uv.xy + c * uv.zw; return o; }"
    "float4 ps(v i) : SV_Target { return t.Sample(s, i.uv) * tint; }";

static struct {
    ID3D11Device *device;
    ID3D11VertexShader *vs;
    ID3D11PixelShader *ps;
    ID3D11Buffer *constants;
    ID3D11BlendState *blend;
    ID3D11DepthStencilState *depth;
    ID3D11RasterizerState *raster;
    ID3D11SamplerState *sampler;
    ID3D11ShaderResourceView *atlas[SHEETS], *black, *art;
    int failed;
} gpu;

static int setup(ID3D11Device *device) {
    HMODULE compiler = LoadLibraryA("d3dcompiler_47.dll");
    pD3DCompile compile = compiler ? (pD3DCompile)(void *)GetProcAddress(compiler, "D3DCompile") : NULL;
    ID3DBlob *v = NULL, *p = NULL;
    if (!compile ||
        FAILED(compile(shader, sizeof shader - 1, NULL, NULL, NULL, "vs", "vs_4_0", 0, 0, &v, NULL)) ||
        FAILED(compile(shader, sizeof shader - 1, NULL, NULL, NULL, "ps", "ps_4_0", 0, 0, &p, NULL)))
        return 0;
    HRESULT r = ID3D11Device_CreateVertexShader(device, ID3D10Blob_GetBufferPointer(v),
                                                ID3D10Blob_GetBufferSize(v), NULL, &gpu.vs);
    if (SUCCEEDED(r))
        r = ID3D11Device_CreatePixelShader(device, ID3D10Blob_GetBufferPointer(p), ID3D10Blob_GetBufferSize(p),
                                           NULL, &gpu.ps);
    ID3D10Blob_Release(v);
    ID3D10Blob_Release(p);
    D3D11_BUFFER_DESC cb = {48, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    D3D11_BLEND_DESC bd = {0};
    bd.RenderTarget[0] = (D3D11_RENDER_TARGET_BLEND_DESC){
        TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
        D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    D3D11_DEPTH_STENCIL_DESC dd = {0};
    D3D11_RASTERIZER_DESC rd = {0};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    D3D11_SAMPLER_DESC sd = {0};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(r) || FAILED(ID3D11Device_CreateBuffer(device, &cb, NULL, &gpu.constants)) ||
        FAILED(ID3D11Device_CreateBlendState(device, &bd, &gpu.blend)) ||
        FAILED(ID3D11Device_CreateDepthStencilState(device, &dd, &gpu.depth)) ||
        FAILED(ID3D11Device_CreateRasterizerState(device, &rd, &gpu.raster)) ||
        FAILED(ID3D11Device_CreateSamplerState(device, &sd, &gpu.sampler)))
        return 0;
    static const uint32_t ink = 0xff000000u;
    D3D11_TEXTURE2D_DESC one = {1, 1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                                D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA odata = {&ink, 4, 0};
    ID3D11Texture2D *ot = NULL;
    if (SUCCEEDED(ID3D11Device_CreateTexture2D(device, &one, &odata, &ot))) {
        ID3D11Device_CreateShaderResourceView(device, (ID3D11Resource *)ot, NULL, &gpu.black);
        ID3D11Texture2D_Release(ot);
    }
    if (pixels[ART]) {
        D3D11_TEXTURE2D_DESC ad = {1920, 1080, 1, 1, DXGI_FORMAT_BC1_UNORM, {1, 0},
                                   D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
        D3D11_SUBRESOURCE_DATA adata = {pixels[ART], 1920 / 4 * 8, 0};
        ID3D11Texture2D *at = NULL;
        if (SUCCEEDED(ID3D11Device_CreateTexture2D(device, &ad, &adata, &at))) {
            ID3D11Device_CreateShaderResourceView(device, (ID3D11Resource *)at, NULL, &gpu.art);
            ID3D11Texture2D_Release(at);
        }
    }
    D3D11_TEXTURE2D_DESC ld = {CELL * LETTERS, CELL, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                               D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA ldata = {letters, CELL * LETTERS * 4, 0};
    ID3D11Texture2D *lt = NULL;
    if (SUCCEEDED(ID3D11Device_CreateTexture2D(device, &ld, &ldata, &lt))) {
        ID3D11Device_CreateShaderResourceView(device, (ID3D11Resource *)lt, NULL, &gpu.atlas[SHEET_LETTERS]);
        ID3D11Texture2D_Release(lt);
    }
    for (int f = 0; f < FAMILIES + 1; f++) {
        if (!pixels[f])
            continue;
        D3D11_TEXTURE2D_DESC td = {ATLAS, ATLAS, MIPS, 1, DXGI_FORMAT_BC3_UNORM, {1, 0},
                                   D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
        D3D11_SUBRESOURCE_DATA data[MIPS];
        const uint8_t *at = pixels[f];
        for (int m = 0; m < MIPS; m++) {
            unsigned side = ATLAS >> m, blocks = side < 4 ? 1 : side / 4;
            data[m] = (D3D11_SUBRESOURCE_DATA){at, blocks * 16, 0};
            at += (size_t)blocks * blocks * 16;
        }
        ID3D11Texture2D *texture = NULL;
        if (SUCCEEDED(ID3D11Device_CreateTexture2D(device, &td, data, &texture))) {
            ID3D11Device_CreateShaderResourceView(device, (ID3D11Resource *)texture, NULL, &gpu.atlas[f]);
            ID3D11Texture2D_Release(texture);
        }
    }
    return 1;
}

#define RELEASE(p) do { if (p) IUnknown_Release((IUnknown *)(p)); } while (0)

static void draw(IDXGISwapChain *chain) {
    struct quad quads[QUADS];
    AcquireSRWLockShared(&lock);
    int count = shown_count, family = shown_family;
    memcpy(quads, shown, sizeof quads);
    ReleaseSRWLockShared(&lock);
    int dark = curtain;
    if ((!count && !dark) || gpu.failed)
        return;
    ID3D11Device *device = NULL;
    if (FAILED(IDXGISwapChain_GetDevice(chain, &IID_ID3D11Device, (void **)&device)))
        return;
    if (gpu.device != device) { /* first frame (the reference is kept) */
        if (gpu.device || !setup(device)) {
            gpu.failed = 1;
            ID3D11Device_Release(device);
            return;
        }
        gpu.device = device;
        ID3D11Device_AddRef(device);
    }
    ID3D11DeviceContext *c = NULL;
    ID3D11Device_GetImmediateContext(device, &c);
    ID3D11Texture2D *back = NULL;
    ID3D11RenderTargetView *target = NULL;
    D3D11_TEXTURE2D_DESC bd;
    if (SUCCEEDED(IDXGISwapChain_GetBuffer(chain, 0, &IID_ID3D11Texture2D, (void **)&back)) &&
        SUCCEEDED(ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)back, NULL, &target))) {
        ID3D11Texture2D_GetDesc(back, &bd);
        /* save everything this draw changes */
        ID3D11RenderTargetView *old_targets[8] = {0};
        ID3D11DepthStencilView *old_dsv = NULL;
        ID3D11BlendState *old_blend = NULL;
        ID3D11DepthStencilState *old_depth = NULL;
        ID3D11RasterizerState *old_raster = NULL;
        ID3D11SamplerState *old_sampler = NULL;
        ID3D11ShaderResourceView *old_view = NULL;
        ID3D11VertexShader *old_vs = NULL;
        ID3D11PixelShader *old_ps = NULL;
        ID3D11GeometryShader *old_gs = NULL;
        ID3D11HullShader *old_hs = NULL;
        ID3D11DomainShader *old_ds = NULL;
        ID3D11Buffer *old_vcb = NULL, *old_pcb = NULL;
        ID3D11InputLayout *old_layout = NULL;
        D3D11_PRIMITIVE_TOPOLOGY old_topology;
        D3D11_VIEWPORT old_viewports[16];
        UINT viewports = 16, stencil, mask;
        float factor[4];
        ID3D11DeviceContext_OMGetRenderTargets(c, 8, old_targets, &old_dsv);
        ID3D11DeviceContext_OMGetBlendState(c, &old_blend, factor, &mask);
        ID3D11DeviceContext_OMGetDepthStencilState(c, &old_depth, &stencil);
        ID3D11DeviceContext_RSGetState(c, &old_raster);
        ID3D11DeviceContext_RSGetViewports(c, &viewports, old_viewports);
        ID3D11DeviceContext_PSGetSamplers(c, 0, 1, &old_sampler);
        ID3D11DeviceContext_PSGetShaderResources(c, 0, 1, &old_view);
        ID3D11DeviceContext_VSGetShader(c, &old_vs, NULL, NULL);
        ID3D11DeviceContext_PSGetShader(c, &old_ps, NULL, NULL);
        ID3D11DeviceContext_GSGetShader(c, &old_gs, NULL, NULL);
        ID3D11DeviceContext_HSGetShader(c, &old_hs, NULL, NULL);
        ID3D11DeviceContext_DSGetShader(c, &old_ds, NULL, NULL);
        ID3D11DeviceContext_VSGetConstantBuffers(c, 0, 1, &old_vcb);
        ID3D11DeviceContext_PSGetConstantBuffers(c, 0, 1, &old_pcb);
        ID3D11DeviceContext_IAGetInputLayout(c, &old_layout);
        ID3D11DeviceContext_IAGetPrimitiveTopology(c, &old_topology);

        D3D11_VIEWPORT vp = {0, 0, (float)bd.Width, (float)bd.Height, 0, 1};
        ID3D11DeviceContext_OMSetRenderTargets(c, 1, &target, NULL);
        ID3D11DeviceContext_OMSetBlendState(c, gpu.blend, NULL, 0xffffffff);
        ID3D11DeviceContext_OMSetDepthStencilState(c, gpu.depth, 0);
        ID3D11DeviceContext_RSSetState(c, gpu.raster);
        ID3D11DeviceContext_RSSetViewports(c, 1, &vp);
        ID3D11DeviceContext_PSSetSamplers(c, 0, 1, &gpu.sampler);
        ID3D11DeviceContext_VSSetShader(c, gpu.vs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(c, gpu.ps, NULL, 0);
        ID3D11DeviceContext_GSSetShader(c, NULL, NULL, 0);
        ID3D11DeviceContext_HSSetShader(c, NULL, NULL, 0);
        ID3D11DeviceContext_DSSetShader(c, NULL, NULL, 0);
        ID3D11DeviceContext_VSSetConstantBuffers(c, 0, 1, &gpu.constants);
        ID3D11DeviceContext_PSSetConstantBuffers(c, 0, 1, &gpu.constants);
        ID3D11DeviceContext_IASetInputLayout(c, NULL);
        ID3D11DeviceContext_IASetPrimitiveTopology(c, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ID3D11ShaderResourceView *cover = gpu.art ? gpu.art : gpu.black;
        if (dark && cover) {
            float k[12] = {0, 0, 1, 1, 0, 0, 1, 1, 1, 1, 1, dark / 255.0f};
            ID3D11DeviceContext_PSSetShaderResources(c, 0, 1, &cover);
            ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)gpu.constants, 0, NULL, k, 0, 0);
            ID3D11DeviceContext_Draw(c, 4, 0);
        }
        for (int i = 0; i < count; i++) {
            int sheet = quads[i].sheet < 0 ? family : quads[i].sheet;
            if (!gpu.atlas[sheet])
                continue;
            float k[12] = {quads[i].x / 1920, quads[i].y / 1080, quads[i].w / 1920, quads[i].h / 1080,
                           quads[i].u, quads[i].v, quads[i].du, quads[i].dv, 1, 1, 1, 1};
            ID3D11DeviceContext_PSSetShaderResources(c, 0, 1, &gpu.atlas[sheet]);
            ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)gpu.constants, 0, NULL, k, 0, 0);
            ID3D11DeviceContext_Draw(c, 4, 0);
        }

        ID3D11DeviceContext_OMSetRenderTargets(c, 8, old_targets, old_dsv);
        ID3D11DeviceContext_OMSetBlendState(c, old_blend, factor, mask);
        ID3D11DeviceContext_OMSetDepthStencilState(c, old_depth, stencil);
        ID3D11DeviceContext_RSSetState(c, old_raster);
        ID3D11DeviceContext_RSSetViewports(c, viewports, old_viewports);
        ID3D11DeviceContext_PSSetSamplers(c, 0, 1, &old_sampler);
        ID3D11DeviceContext_PSSetShaderResources(c, 0, 1, &old_view);
        ID3D11DeviceContext_VSSetShader(c, old_vs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(c, old_ps, NULL, 0);
        ID3D11DeviceContext_GSSetShader(c, old_gs, NULL, 0);
        ID3D11DeviceContext_HSSetShader(c, old_hs, NULL, 0);
        ID3D11DeviceContext_DSSetShader(c, old_ds, NULL, 0);
        ID3D11DeviceContext_VSSetConstantBuffers(c, 0, 1, &old_vcb);
        ID3D11DeviceContext_PSSetConstantBuffers(c, 0, 1, &old_pcb);
        ID3D11DeviceContext_IASetInputLayout(c, old_layout);
        ID3D11DeviceContext_IASetPrimitiveTopology(c, old_topology);
        for (int i = 0; i < 8; i++)
            RELEASE(old_targets[i]);
        RELEASE(old_dsv); RELEASE(old_blend); RELEASE(old_depth); RELEASE(old_raster); RELEASE(old_sampler);
        RELEASE(old_view); RELEASE(old_vs); RELEASE(old_ps); RELEASE(old_gs); RELEASE(old_hs);
        RELEASE(old_ds); RELEASE(old_vcb); RELEASE(old_pcb); RELEASE(old_layout);
    }
    /* nothing of the back buffer may stay referenced, or the game could not resize it */
    RELEASE(target);
    RELEASE(back);
    RELEASE(c);
    ID3D11Device_Release(device);
}

typedef HRESULT(WINAPI *present_fn)(IDXGISwapChain *, UINT, UINT);
static present_fn next_present;

static HRESULT WINAPI present(IDXGISwapChain *chain, UINT interval, UINT flags) {
    draw(chain);
    return next_present(chain, interval, flags);
}

int glyphs_ready(uint8_t *hook, void (*log)(const char *, unsigned)) {
    static int loaded, installed;
    if (!hook)
        return 0;
    if (!loaded) {
        if (!GetModuleHandleA("oo2core_8_win64.dll"))
            return 0;
        loaded = 1;
        render_letters();
        for (int f = 0; f < FAMILIES + 2; f++) {
            pixels[f] = unpack(f);
            log(f == ART ? "splash art read" : "button atlas read", pixels[f] != NULL);
        }
    }
    /* The hook's detour ends by calling through this pointer, after drawing its own text. */
    void *volatile *slot = (void *volatile *)(hook + 0x5d0b0);
    if (*slot && *slot != (void *)present) {
        next_present = (present_fn)*slot;
        InterlockedExchangePointer(slot, (void *)present);
        installed = 1;
        log("icon drawing installed", 1);
    }
    return installed && pixels[FAMILY_XBOX] && !gpu.failed;
}
