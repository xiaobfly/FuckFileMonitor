// FuckFileMonitor.cpp : 此文件包含 "main" 函数。程序执行将在此处开始并结束。
//

#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <io.h>
#include <new>
#include <string>
#include <vector>

constexpr char kNameXorKey = 'x';

struct FileInformation
{
    size_t encSize;
    size_t picSize;
    char picName[64];
};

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

bool encrypt(const std::string& pic, const std::string& zip, const std::string& save)
{
    bool result = false;
    bool outputStarted = false;
    do
    {
        FileInformation fileInfo = {};
        const auto name = getPathFileName(zip);
        if (name.empty() || name.length() >= sizeof(fileInfo.picName))
        {
            std::printf("volume name too long: %s\n", name.c_str());
            break;
        }
        name.copy(fileInfo.picName, name.length());

        for (size_t i = 0; i < sizeof(fileInfo.picName); ++i)
        {
            if (fileInfo.picName[i])
            {
                fileInfo.picName[i] ^= kNameXorKey;
            }
        }

        {
            const auto picData = getFileContent(pic);
            if (picData.empty())
            {
                std::printf("get file content fail!\n");
                break;
            }

            fileInfo.picSize = picData.size();
            outputStarted = true;
            if (!setFileContent(save, picData.data(), picData.size(), false))
            {
                std::printf("set file content fail!\n");
                break;
            }
        }

        {
            const auto zipData = getFileContent(zip);
            if (zipData.empty())
            {
                std::printf("get file content fail!\n");
                break;
            }

            fileInfo.encSize = zipData.size();
            if (!setFileContent(save, zipData.data(), zipData.size(), true))
            {
                std::printf("set file content fail!\n");
                break;
            }
        }

        std::array<char, sizeof(FileInformation)> trailer = {};
        std::memcpy(trailer.data(), &fileInfo, sizeof(fileInfo));
        if (!setFileContent(save, trailer.data(), trailer.size(), true))
        {
            std::printf("set file content fail!\n");
            break;
        }

        result = true;
    } while (false);

    if (!result && outputStarted)
    {
        std::remove(save.c_str());
    }
    return result;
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

bool decrypt(const std::string& zip, const std::string& saveDir)
{
    const auto content = getFileContent(zip);
    if (content.empty())
    {
        std::printf("get file content fail!\n");
        return false;
    }

    bool result = false;
    do
    {
        if (content.size() < sizeof(FileInformation))
        {
            std::printf("file too small!\n");
            break;
        }

        FileInformation fileInfo = {};
        std::memcpy(&fileInfo, content.data() + content.size() - sizeof(FileInformation), sizeof(FileInformation));

        const auto payloadSize = content.size() - sizeof(FileInformation);
        if (fileInfo.picSize > payloadSize || fileInfo.encSize > payloadSize - fileInfo.picSize)
        {
            std::printf("analyze file information fail!\n");
            break;
        }

        size_t nameLength = 0;
        while (nameLength < sizeof(fileInfo.picName) && fileInfo.picName[nameLength] != '\0')
        {
            ++nameLength;
        }
        if (nameLength == 0 || nameLength == sizeof(fileInfo.picName))
        {
            std::printf("get file information name fail!\n");
            break;
        }

        std::string picName(fileInfo.picName, nameLength);
        for (size_t i = 0; i < picName.length(); ++i)
        {
            picName[i] ^= kNameXorKey;
        }

        if (!isValidFileName(picName))
        {
            std::printf("invalid file name in container!\n");
            break;
        }

        const auto path = saveDir + "\\" + picName;
        if (!setFileContent(path, content.data() + fileInfo.picSize, fileInfo.encSize, false))
        {
            std::printf("set file content fail!\n");
            break;
        }

        result = true;
    } while (false);

    return result;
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
    for (size_t i = 0, j = 0, k = 0; i < files.size(); ++i, ++j)
    {
        if (enc)
        {
            if (j >= picfiles.size())
            {
                j = 0;
                ++k;
            }

            const auto picName = getPathFileName(picfiles[j]);
            const auto dot = picName.rfind('.');
            if (dot == std::string::npos || dot == 0 || dot + 1 >= picName.length())
            {
                std::printf("unsupported picture name: %s\n", picfiles[j].c_str());
                ++failures;
                continue;
            }

            const auto stem = picName.substr(0, dot);
            const auto extension = picName.substr(dot + 1);
            const auto name = outputDir + "\\" + stem + std::to_string(k) + "." + extension;
            std::printf("encrypt %s - %s - %s\n", picfiles[j].c_str(), files[i].c_str(), name.c_str());

            if (encrypt(picfiles[j], files[i], name))
            {
                std::printf("encrypt %s - %s - %s done!\n", picfiles[j].c_str(), files[i].c_str(), name.c_str());
            }
            else
            {
                ++failures;
            }
        }
        else
        {
            if (decrypt(files[i], outputDir))
            {
                std::printf("decrypt %s - %s done!\n", files[i].c_str(), outputDir.c_str());
            }
            else
            {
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
