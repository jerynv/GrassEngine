#include <dxc/dxcapi.h>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
int main(int argc, char **argv) {
    if (argc < 4)
        return 1;
    IDxcUtils *utils = nullptr;
    IDxcCompiler3 *compiler = nullptr;
    IDxcIncludeHandler *includes = nullptr;
    if (FAILED(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&utils))))
        return 2;
    if (FAILED(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler))))
        return 3;
    if (FAILED(utils->CreateDefaultIncludeHandler(&includes)))
        return 4;
    std::ifstream src(argv[1]);
    std::string source((std::istreambuf_iterator<char>(src)), std::istreambuf_iterator<char>());
    DxcBuffer buf = {source.data(), source.size(), DXC_CP_UTF8};
    std::vector<std::wstring> args;
    for (int i = 3; i < argc; i++) {
        std::string narrow(argv[i]);
        args.emplace_back(narrow.begin(), narrow.end());
    }
    std::vector<LPCWSTR> ptr;
    for (auto &arg : args)
        ptr.push_back(arg.c_str());
    IDxcResult *result = nullptr;
    if (FAILED(compiler->Compile(&buf, ptr.data(), ptr.size(), includes, IID_PPV_ARGS(&result))))
        return 5;
    IDxcBlobUtf8 *err = nullptr;
    result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&err), nullptr);
    if (err && err->GetStringLength())
        std::cerr << err->GetStringPointer() << std::endl;
    HRESULT status;
    result->GetStatus(&status);
    if (FAILED(status))
        return 6;
    IDxcBlob *output = nullptr;
    result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&output), nullptr);
    if (!output)
        return 7;
    std::ofstream f(argv[2], std::ios::binary);
    f.write((char *)output->GetBufferPointer(), output->GetBufferSize());
    return 0;
}
