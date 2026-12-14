// dnf_extract.py에서 ctypes로 부르는 리소스 해제 DLL (오프라인 도구, 게임 코드에는 링크하지 않음)
//  - Oodle 해제: ooz (GPL-3, tools/ooz)
//  - BC7 / BC7Prep 해제: DNFVision texture codec (MIT) = bcdec (MIT) + BC7Prep 역변환 (Apache-2.0, CUE4Parse 출처). tools/texcodec
#include <cstddef>
#include <cstdint>
typedef unsigned char byte;
typedef int DnfError;
int Kraken_Decompress(const byte* src, size_t src_len, byte* dst, size_t dst_len);
extern "C" DnfError dnf_bc7_decode_dds_limited(const uint8_t*, size_t, size_t, uint8_t**, int*, int*);
extern "C" void dnfvision_texture_free(void*);

extern "C" __declspec(dllexport) int ooz_decompress(const byte* src, size_t src_len, byte* dst, size_t dst_len)
{
    return Kraken_Decompress(src, src_len, dst, dst_len);
}
// BC7 DDS(BC7Prep 포함) → RGBA8. 성공 0. 결과는 tex_free로 해제
extern "C" __declspec(dllexport) int bc7_decode(const uint8_t* dds, size_t len, uint8_t** out, int* w, int* h)
{
    return dnf_bc7_decode_dds_limited(dds, len, size_t(1) << 30, out, w, h);
}
extern "C" __declspec(dllexport) void tex_free(void* p) { dnfvision_texture_free(p); }
