#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>

using string_path=char[MAX_PATH];
using u8=unsigned char;
static string_path test_file;
static struct TestFilesystem {
    void update_path(string_path& out,const char*,const char*) const {strcpy_s(out,test_file);}
} FS;
template<class... Args> void Msg(const char* format,Args... args){std::printf(format,args...);std::puts("");}
static void xr_strlwr(char (&text)[33]){_strlwr_s(text);}
#include "b0-identity-source.h"

int main()
{
    string_path directory;
    if(!GetTempPathA(MAX_PATH,directory) || !GetTempFileNameA(directory,"xrc",0,test_file))return 1;
    struct Cleanup {~Cleanup(){DeleteFileA(test_file);}} cleanup;
    if(!DeleteFileA(test_file))return 1;
    char first[33],again[33];
    if(!coop_read_identity(first) || !coop_read_identity(again) || strcmp(first,again))return 1;
    HANDLE locked=CreateFileA(test_file,GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(locked==INVALID_HANDLE_VALUE)return 1;
    const bool refused=!coop_read_identity(again) && !again[0];CloseHandle(locked);
    if(!refused || !coop_read_identity(again) || strcmp(first,again))return 1;
    std::string legacy="0123456789ABCDEF0123456789ABCDEF";legacy.append("\0\r\n",3);
    for(const auto& value:{legacy,legacy+"?",std::string(31,'1'),std::string(65,'1')}) {
        FILE* file=nullptr;if(fopen_s(&file,test_file,"wb") || !file)return 1;
        const bool written=fwrite(value.data(),1,value.size(),file)==value.size();fclose(file);
        if(!written || coop_read_identity(again)!=(value==legacy))return 1;
        if(value==legacy && strcmp(again,"0123456789abcdef0123456789abcdef"))return 1;
        char contents[66];if(fopen_s(&file,test_file,"rb") || !file)return 1;
        const auto size=fread(contents,1,sizeof(contents),file);fclose(file);
        if(std::string(contents,size)!=value)return 1;
    }
    std::puts("PASS real profile file creation, reopen, locking and legacy formats");
    return 0;
}
