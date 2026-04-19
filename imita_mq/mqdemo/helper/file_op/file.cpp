#include <cstddef>
#include<string.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <ios>
#include<iostream>
#include <stdexcept>
#include <string>
#include<sys/stat.h>
#include<sys/types.h>
#include<cerrno>
#include<stdlib.h>

class Filehelper
{
public:
    Filehelper(const std::string &filename)
    :filename_(filename)
    {
    }

    //1.判断目标文件是否存在
    bool exist()
    {
        //(1)stat函数的认识
        struct stat st;
        return (stat(filename_.c_str(),&st) == 0);
    }

    //2.返回目标文件的大小
    size_t size()
    {
        //（1）stat函数的认识，获取文件相关信息
        struct stat st;
        int ret = stat(filename_.c_str(),&st);
        if( ret < 0 )
        {
            return 0;
        }
        return st.size;
    }

    //3.读取文件中任意位置的数据
    //这块有点没搞懂  body是什么  我们读取数据不就是要获取数据存储起来吗
    //body不久应该是我们要读取的参数吗？所以应该就是输出型参数啊
    bool read(char* body,size_t offset,size_t len)
    {
        //(1)打开文件
        std::ifstream ifs(filename_,std::ios::binary | std::ios::in);
        if(ifs.is_open() == false)
        {
            ELOG("%s,文件打开失败！",filename_.c_str());
            return false;
        }
        //(2)跳转到offset所在位置
        ifs.seekg(offset,std::ios::beg);
        //(3)读取文件数据到body
        ifs.read(body,len);
        if(ifs.good() == false)
        {
            ELOG("%s 文件读取数据失败！",filename_.c_str());
            ifs.close();
            return false;
        }
        //(4)关闭文件
        ifs.close();
        return true;
    }
    bool read(std::string &body)
    {
        size_t fsize = this->size();
        body.resize(fsize);
        return read(&body[0],0,fsize);
    }

    //4.向文件中写入数据
    bool write(const char* body,size_t offset,size_t len)
    {
        //(1)打开文件
        std::fstream fs(filename_,std::ios::binary | std::ios::in | std::ios::out);
        if(fs.is_open() == false)
        {
            ELOG("%s,文件打开失败！",filename_.c_str());
            return false;
        }
        //(2)跳转到offset所在位置
        fs.seekp(offset,std::ios::beg);
        //(3)将数据body写入文件
        fs.write(body,len);
        if(fs.good() == false)
        {
            ELOG("%s 文件写入数据失败！",filename_.c_str());
            fs.close();
            return false;
        }
        //(4)关闭文件
        fs.close();
        return true;
    }

    bool write(const std::string &body)
    {
        return write(body.c_str(),0,body.size());

    }

    //5.文件重命名
    bool rename(const std::string& newname)
    {
        return (::rename(filename_.c_str(), newname.c_str()) == 0);
    }

    //6.获取文件的所在目录的具体路径
    std::string patentDiectory()
    {
        //aaa/bbb/ccc/ddd
        size_t des = filename_.find_last_of("/");
        if(des == std::string::npos)
        {
            //aaa.txt
            return "./";
        };
        std::string path = filename_.substr(0,des);
        return path;
    }

    //7.创建文件
    bool createFile(const std::string& filename)
    {
        std::fstream ofs(filename,std::ios::binary | std::ios::out);
        if(ofs.is_open() == false)
        {
            ELOG("%s,文件打开失败！",filename.c_str());
            return false;
        }
        ofs.close();
        return true;
    }

    //8.移除文件
    bool removeFile(const std::string& filename)
    {
        return (::remove(filename.c_str()) == 0);
    }

    //9.创建目录
    bool createDiectory(const std::string& path)
    {
        // aaa/bbb/ccc/ 从头开始一级一级的创建
        size_t cur = 0, des = 0;
        while(cur  < path.size())
        {
            des = path.find('/',cur);
            if(des == std::string::npos)
            {
                return (mkdir(path.c_str(),0775) == 0);
            }

            std::string subpath = path.substr(0,des);
            int ret = mkdir(subpath.c_str(),0775);
            if(ret != 0 && errno != EEXIST)
            {
                ELOG("创建目录%s失败，错误原因%s",subpath.c_str(),strerror(errno));
                return false;
            }
            cur = des + 1;
        }
        return true;
    }

    //10.移除目录
    bool removeDiectory(const std::string& path)
    {
        //rm rf path
        std::string cmd = "rm -rf " + path;
        return(system(cmd.c_str()) != -1);
    }



private:
    std::string filename_;

};
