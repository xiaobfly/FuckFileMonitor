// FuckFileMonitor.cpp : 此文件包含 "main" 函数。程序执行将在此处开始并结束。
//

#define NOMINMAX
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <io.h>
#include <new>
#include <string>
#include <utility>
#include <vector>

constexpr uint32_t kMagic = 0x314D4646;
constexpr uint32_t kVersion = 1;
constexpr uint64_t kMaxVolumeSize = 512ull * 1024 * 1024;
constexpr size_t kChannels = 3;
constexpr size_t kVolumeNameSize = 64;

#pragma pack(push, 1)
struct StegoHeader
{
    uint32_t magic;
    uint32_t version;
    uint64_t groupId;
    uint64_t payloadSize;
    uint64_t shardOffset;
    uint64_t shardSize;
    uint32_t payloadCrc;
    char volumeName[kVolumeNameSize];
};
#pragma pack(pop)

static_assert(sizeof(StegoHeader) == 108, "unexpected StegoHeader size");

std::string getPathFileName(const std::string& path)
{
    std::string name(path);
    auto pos = name.rfind('\\');
    if (std::string::npos == pos)
    {
        pos = name.rfind('/');
    }
    if (std::string::npos != pos)
    {
        name = name.substr(pos + 1);
    }
    return name;
}

std::vector<std::string> getDirectoryFiles(const std::string& dir)
{
    std::vector<std::string> files;
    struct _finddata_t fileinfo = {};
    auto hFile = _findfirst((dir + "\\*.*").c_str(), &fileinfo);
    if (hFile != -1)
    {
        do
        {
            if (!(fileinfo.attrib & _A_SUBDIR))
            {
                if (std::strcmp(fileinfo.name, ".") != 0 && std::strcmp(fileinfo.name, "..") != 0)
                {
                    files.push_back(dir + "\\" + fileinfo.name);
                }
            }
        } while (_findnext(hFile, &fileinfo) == 0);
        _findclose(hFile);
    }
    return files;
}

std::vector<char> getFileContent(const std::string& path)
{
    std::ifstream in(path, std::ios::in | std::ios::binary | std::ios::ate);
    if (!in.is_open())
    {
        std::printf("open file fail!\n");
        return {};
    }

    const auto end = in.tellg();
    if (end == std::ifstream::pos_type(-1))
    {
        std::printf("get file size fail!\n");
        return {};
    }

    const auto total = static_cast<size_t>(static_cast<std::streamoff>(end));
    if (total == 0)
    {
        std::printf("file is empty!\n");
        return {};
    }

    std::vector<char> data;
    try
    {
        data.resize(total);
    }
    catch (const std::bad_alloc&)
    {
        std::printf("out of memory!\n");
        return {};
    }

    in.seekg(0, std::ios::beg);
    in.read(data.data(), static_cast<std::streamsize>(data.size()));
    if (in.gcount() != static_cast<std::streamsize>(data.size()))
    {
        std::printf("read file fail!\n");
        return {};
    }

    in.close();
    return data;
}

bool setFileContent(const std::string& path, const char* buffer, size_t size, bool append)
{
    if (!buffer || !size)
    {
        std::printf("parameter fail!\n");
        return false;
    }

    auto mode = std::ios::out | std::ios::binary;
    if (append)
    {
        mode |= std::ios::app;
    }
    else
    {
        mode |= std::ios::trunc;
    }

    std::ofstream out(path, mode);
    if (!out.is_open())
    {
        std::printf("open write file fail!\n");
        return false;
    }

    out.write(buffer, static_cast<std::streamsize>(size));
    if (!out)
    {
        std::printf("write file fail!\n");
        return false;
    }

    out.close();
    if (!out)
    {
        std::printf("close file fail!\n");
        return false;
    }
    return true;
}

struct ComInitializer
{
    bool initialized = false;

    ComInitializer()
    {
        initialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    }

    ~ComInitializer()
    {
        if (initialized)
        {
            CoUninitialize();
        }
    }

    ComInitializer(const ComInitializer&) = delete;
    ComInitializer& operator=(const ComInitializer&) = delete;
};

std::wstring widen(const std::string& value)
{
    if (value.empty())
    {
        return {};
    }

    const auto length = static_cast<int>(value.length());
    const int count = MultiByteToWideChar(CP_ACP, 0, value.c_str(), length, nullptr, 0);
    if (count <= 0)
    {
        return {};
    }

    std::wstring result(static_cast<size_t>(count), L'\0');
    if (MultiByteToWideChar(CP_ACP, 0, value.c_str(), length, &result[0], count) != count)
    {
        return {};
    }
    return result;
}

bool decodePng(IWICImagingFactory* factory, const std::string& path,
               std::vector<uint8_t>& pixels, UINT& width, UINT& height)
{
    const auto widePath = widen(path);
    if (widePath.empty())
    {
        std::printf("convert path fail!\n");
        return false;
    }

    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(widePath.c_str(), nullptr, GENERIC_READ,
                                                  WICDecodeMetadataCacheOnDemand, &decoder)))
    {
        std::printf("decode png fail: %s\n", path.c_str());
        return false;
    }

    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(frame->GetSize(&width, &height)) ||
        width == 0 || height == 0)
    {
        std::printf("get png frame fail: %s\n", path.c_str());
        return false;
    }

    const auto stride = static_cast<uint64_t>(width) * 4;
    const auto total = stride * height;
    if (width > UINT_MAX / 4 || total > UINT_MAX)
    {
        std::printf("png too large: %s\n", path.c_str());
        return false;
    }

    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom)))
    {
        std::printf("convert png fail: %s\n", path.c_str());
        return false;
    }

    try
    {
        pixels.resize(static_cast<size_t>(total));
    }
    catch (const std::bad_alloc&)
    {
        std::printf("out of memory!\n");
        return false;
    }

    if (FAILED(converter->CopyPixels(nullptr, static_cast<UINT>(stride),
                                     static_cast<UINT>(total), pixels.data())))
    {
        std::printf("copy png pixels fail: %s\n", path.c_str());
        return false;
    }
    return true;
}

bool encodePng(IWICImagingFactory* factory, const std::string& path,
               std::vector<uint8_t>& pixels, UINT width, UINT height)
{
    const auto widePath = widen(path);
    if (widePath.empty())
    {
        std::printf("convert path fail!\n");
        return false;
    }

    const auto stride = static_cast<uint64_t>(width) * 4;
    if (width == 0 || height == 0 || stride > UINT_MAX || stride * height != pixels.size())
    {
        std::printf("pixel buffer size mismatch!\n");
        return false;
    }

    Microsoft::WRL::ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromFilename(widePath.c_str(), GENERIC_WRITE)))
    {
        std::printf("create png stream fail: %s\n", path.c_str());
        return false;
    }

    Microsoft::WRL::ComPtr<IWICBitmapEncoder> encoder;
    if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)))
    {
        std::printf("create png encoder fail: %s\n", path.c_str());
        return false;
    }

    Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(encoder->CreateNewFrame(&frame, nullptr)) ||
        FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(width, height)))
    {
        std::printf("create png frame fail: %s\n", path.c_str());
        return false;
    }

    WICPixelFormatGUID format = GUID_WICPixelFormat32bppRGBA;
    if (FAILED(frame->SetPixelFormat(&format)))
    {
        std::printf("png format not supported: %s\n", path.c_str());
        return false;
    }
    if (!IsEqualGUID(format, GUID_WICPixelFormat32bppRGBA))
    {
        if (!IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA))
        {
            std::printf("png format not supported: %s\n", path.c_str());
            return false;
        }
        for (size_t i = 0; i + 3 < pixels.size(); i += 4)
        {
            std::swap(pixels[i], pixels[i + 2]);
        }
    }

    if (FAILED(frame->WritePixels(height, static_cast<UINT>(stride),
                                  static_cast<UINT>(pixels.size()), pixels.data())) ||
        FAILED(frame->Commit()) ||
        FAILED(encoder->Commit()))
    {
        std::printf("write png fail: %s\n", path.c_str());
        return false;
    }
    return true;
}

uint64_t fnv1a(const std::string& value)
{
    uint64_t hash = 14695981039346656037ull;
    for (const char character : value)
    {
        hash ^= static_cast<uint8_t>(character);
        hash *= 1099511628211ull;
    }
    return hash;
}

std::array<uint32_t, 256> makeCrc32Table()
{
    std::array<uint32_t, 256> table = {};
    for (size_t i = 0; i < table.size(); ++i)
    {
        auto value = static_cast<uint32_t>(i);
        for (int bit = 0; bit < 8; ++bit)
        {
            value = (value & 1u) != 0 ? (value >> 1) ^ 0xEDB88320u : (value >> 1);
        }
        table[i] = value;
    }
    return table;
}

uint32_t crc32(const void* data, size_t size)
{
    static const auto table = makeCrc32Table();
    const auto bytes = static_cast<const uint8_t*>(data);
    uint32_t value = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; ++i)
    {
        value = table[(value ^ bytes[i]) & 0xFFu] ^ (value >> 8);
    }
    return value ^ 0xFFFFFFFFu;
}

size_t lsbCapacityBytes(UINT width, UINT height)
{
    return static_cast<size_t>(static_cast<uint64_t>(width) * height * kChannels / 8);
}

void setLsbBit(std::vector<uint8_t>& pixels, size_t bitIndex, bool value)
{
    const size_t index = bitIndex / kChannels * 4 + bitIndex % kChannels;
    if (value)
    {
        pixels[index] |= 1u;
    }
    else
    {
        pixels[index] &= static_cast<uint8_t>(0xFEu);
    }
}

bool getLsbBit(const std::vector<uint8_t>& pixels, size_t bitIndex)
{
    return (pixels[bitIndex / kChannels * 4 + bitIndex % kChannels] & 1u) != 0;
}

void writeBits(const void* data, size_t size, std::vector<uint8_t>& pixels, size_t& bitIndex)
{
    const auto bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i)
    {
        for (size_t bit = 0; bit < 8; ++bit)
        {
            setLsbBit(pixels, bitIndex, ((bytes[i] >> bit) & 1u) != 0);
            ++bitIndex;
        }
    }
}

void readBits(void* data, size_t size, const std::vector<uint8_t>& pixels, size_t& bitIndex)
{
    const auto bytes = static_cast<uint8_t*>(data);
    for (size_t i = 0; i < size; ++i)
    {
        uint8_t value = 0;
        for (size_t bit = 0; bit < 8; ++bit)
        {
            if (getLsbBit(pixels, bitIndex))
            {
                value |= static_cast<uint8_t>(1u << bit);
            }
            ++bitIndex;
        }
        bytes[i] = value;
    }
}

bool getFileStem(const std::string& path, std::string& stem)
{
    const auto name = getPathFileName(path);
    const auto dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= name.length())
    {
        std::printf("unsupported picture name: %s\n", path.c_str());
        return false;
    }
    stem = name.substr(0, dot);
    return true;
}

bool isValidFileName(const std::string& name)
{
    if (name.empty() || name == "." || name == "..")
    {
        return false;
    }
    if (name.find("..") != std::string::npos)
    {
        return false;
    }
    return name.find_first_of("\\/:*?\"<>|") == std::string::npos;
}

struct VolumeAssembly
{
    uint64_t groupId = 0;
    uint32_t payloadCrc = 0;
    std::string name;
    std::vector<char> data;
    std::vector<bool> received;
    size_t receivedCount = 0;
    bool complete = false;
};

bool encryptVolume(IWICImagingFactory* factory,
                   const std::vector<std::string>& picFiles,
                   const std::string& volumePath,
                   const std::string& outputDir,
                   size_t& outputIndex)
{
    const auto volumeName = getPathFileName(volumePath);
    if (!isValidFileName(volumeName) || volumeName.length() >= kVolumeNameSize)
    {
        std::printf("volume name not supported: %s\n", volumeName.c_str());
        return false;
    }

    const auto volume = getFileContent(volumePath);
    if (volume.empty())
    {
        std::printf("get file content fail!\n");
        return false;
    }

    if (volume.size() > kMaxVolumeSize)
    {
        std::printf("volume too large: %s\n", volumePath.c_str());
        return false;
    }

    const auto payloadCrc = crc32(volume.data(), volume.size());
    const auto groupId = fnv1a(volumeName);
    std::vector<std::string> written;
    size_t offset = 0;
    bool result = true;

    while (offset < volume.size())
    {
        const auto& carrier = picFiles[outputIndex % picFiles.size()];
        std::string stem;
        if (!getFileStem(carrier, stem))
        {
            result = false;
            break;
        }

        std::vector<uint8_t> pixels;
        UINT width = 0;
        UINT height = 0;
        if (!decodePng(factory, carrier, pixels, width, height))
        {
            result = false;
            break;
        }

        const size_t capacity = lsbCapacityBytes(width, height);
        if (capacity <= sizeof(StegoHeader))
        {
            std::printf("carrier too small: %s\n", carrier.c_str());
            result = false;
            break;
        }

        const size_t shardSize = std::min<size_t>(volume.size() - offset, capacity - sizeof(StegoHeader));

        StegoHeader header = {};
        header.magic = kMagic;
        header.version = kVersion;
        header.groupId = groupId;
        header.payloadSize = volume.size();
        header.shardOffset = offset;
        header.shardSize = shardSize;
        header.payloadCrc = payloadCrc;
        std::memcpy(header.volumeName, volumeName.c_str(), volumeName.length());

        std::array<uint8_t, sizeof(StegoHeader)> headerBytes = {};
        std::memcpy(headerBytes.data(), &header, sizeof(header));

        size_t bitIndex = 0;
        writeBits(headerBytes.data(), headerBytes.size(), pixels, bitIndex);
        writeBits(volume.data() + offset, shardSize, pixels, bitIndex);

        const auto outputPath = outputDir + "\\" + stem + std::to_string(outputIndex) + ".png";
        if (_access(outputPath.c_str(), 0) == 0)
        {
            std::printf("output name collision: %s\n", outputPath.c_str());
            result = false;
            break;
        }
        std::printf("encrypt %s - %s - %s\n", carrier.c_str(), volumePath.c_str(), outputPath.c_str());
        written.push_back(outputPath);
        if (!encodePng(factory, outputPath, pixels, width, height))
        {
            result = false;
            break;
        }

        ++outputIndex;
        offset += shardSize;
    }

    if (!result)
    {
        for (const auto& path : written)
        {
            std::remove(path.c_str());
        }
    }
    return result;
}

bool decryptImage(IWICImagingFactory* factory,
                  const std::string& imagePath,
                  const std::string& outputDir,
                  std::vector<VolumeAssembly>& assemblies)
{
    std::vector<uint8_t> pixels;
    UINT width = 0;
    UINT height = 0;
    if (!decodePng(factory, imagePath, pixels, width, height))
    {
        return false;
    }

    const size_t capacity = lsbCapacityBytes(width, height);
    if (capacity < sizeof(StegoHeader))
    {
        std::printf("image too small: %s\n", imagePath.c_str());
        return false;
    }

    size_t bitIndex = 0;
    std::array<uint8_t, sizeof(StegoHeader)> headerBytes = {};
    readBits(headerBytes.data(), headerBytes.size(), pixels, bitIndex);

    StegoHeader header = {};
    std::memcpy(&header, headerBytes.data(), sizeof(header));

    if (header.magic != kMagic || header.version != kVersion)
    {
        std::printf("not a stego image: %s\n", imagePath.c_str());
        return false;
    }
    if (header.payloadSize == 0 || header.payloadSize > kMaxVolumeSize ||
        header.shardSize == 0 || header.shardOffset > header.payloadSize ||
        header.shardSize > header.payloadSize - header.shardOffset)
    {
        std::printf("bad shard range: %s\n", imagePath.c_str());
        return false;
    }

    size_t nameLength = 0;
    while (nameLength < kVolumeNameSize && header.volumeName[nameLength] != '\0')
    {
        ++nameLength;
    }
    if (nameLength == 0 || nameLength == kVolumeNameSize)
    {
        std::printf("bad volume name in image: %s\n", imagePath.c_str());
        return false;
    }

    const std::string volumeName(header.volumeName, nameLength);
    if (!isValidFileName(volumeName) || header.groupId != fnv1a(volumeName))
    {
        std::printf("invalid volume name in image: %s\n", imagePath.c_str());
        return false;
    }

    if (sizeof(StegoHeader) + header.shardSize > capacity)
    {
        std::printf("shard beyond image capacity: %s\n", imagePath.c_str());
        return false;
    }

    VolumeAssembly* assembly = nullptr;
    for (auto& item : assemblies)
    {
        if (item.groupId == header.groupId)
        {
            assembly = &item;
            break;
        }
    }

    if (assembly == nullptr)
    {
        VolumeAssembly created;
        created.groupId = header.groupId;
        created.payloadCrc = header.payloadCrc;
        created.name = volumeName;
        try
        {
            created.data.resize(static_cast<size_t>(header.payloadSize));
        }
        catch (const std::bad_alloc&)
        {
            std::printf("out of memory!\n");
            return false;
        }
        created.received.assign(created.data.size(), false);
        assemblies.push_back(std::move(created));
        assembly = &assemblies.back();
    }
    else if (assembly->payloadCrc != header.payloadCrc ||
             assembly->data.size() != header.payloadSize ||
             assembly->name != volumeName)
    {
        std::printf("inconsistent shards: %s\n", volumeName.c_str());
        return false;
    }

    const auto offset = static_cast<size_t>(header.shardOffset);
    const auto shardSize = static_cast<size_t>(header.shardSize);
    for (size_t i = 0; i < shardSize; ++i)
    {
        if (assembly->received[offset + i])
        {
            std::printf("overlapping shards: %s\n", volumeName.c_str());
            return false;
        }
    }

    readBits(assembly->data.data() + offset, shardSize, pixels, bitIndex);
    for (size_t i = 0; i < shardSize; ++i)
    {
        assembly->received[offset + i] = true;
    }
    assembly->receivedCount += shardSize;

    if (assembly->receivedCount == assembly->data.size())
    {
        if (crc32(assembly->data.data(), assembly->data.size()) != assembly->payloadCrc)
        {
            std::printf("crc mismatch: %s\n", volumeName.c_str());
            return false;
        }
        if (!setFileContent(outputDir + "\\" + volumeName, assembly->data.data(), assembly->data.size(), false))
        {
            return false;
        }
        assembly->complete = true;
    }

    return true;
}

void printUsage()
{
    std::printf("usage:\n");
    std::printf("  FuckFileMonitor.exe encrypt <picDir> <volumeDir> <outDir>\n");
    std::printf("  FuckFileMonitor.exe decrypt <unused> <inDir> <outDir>\n");
}

int main(int argc, char* argv[])
{
    if (argc < 5)
    {
        printUsage();
        return 1;
    }

    const std::string type(argv[1]);
    bool enc = false;
    if (type == "encrypt")
    {
        enc = true;
    }
    else if (type == "decrypt")
    {
        enc = false;
    }
    else
    {
        printUsage();
        return 1;
    }

    ComInitializer com;
    if (!com.initialized)
    {
        std::printf("com initialize fail!\n");
        return 1;
    }

    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(factory.GetAddressOf()))))
    {
        std::printf("create wic factory fail!\n");
        return 1;
    }

    const std::string picDir(argv[2]);
    std::vector<std::string> picfiles;
    if (enc)
    {
        picfiles = getDirectoryFiles(picDir);
        if (picfiles.empty())
        {
            std::printf("get picfiles fail!\n");
            return 1;
        }
    }

    const std::string inputDir(argv[3]);
    const auto files = getDirectoryFiles(inputDir);
    if (files.empty())
    {
        std::printf("get files fail!\n");
        return 1;
    }

    const std::string outputDir(argv[4]);
    size_t failures = 0;
    if (enc)
    {
        size_t outputIndex = 0;
        for (const auto& file : files)
        {
            if (!encryptVolume(factory.Get(), picfiles, file, outputDir, outputIndex))
            {
                ++failures;
            }
        }
    }
    else
    {
        std::vector<VolumeAssembly> assemblies;
        for (const auto& file : files)
        {
            if (!decryptImage(factory.Get(), file, outputDir, assemblies))
            {
                ++failures;
            }
        }
        for (const auto& assembly : assemblies)
        {
            if (!assembly.complete)
            {
                std::printf("missing shards: %s\n", assembly.name.c_str());
                ++failures;
            }
        }
    }

    if (failures > 0)
    {
        std::printf("%zu file(s) failed.\n", failures);
        return 1;
    }
    return 0;
}
