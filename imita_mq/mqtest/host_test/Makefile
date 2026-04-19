# 编译器和编译选项
CXX = g++
CXXFLAGS = -g -std=c++11 -Wall

# 依赖的库 (注意 sqlite3 和 protobuf)
LIBS = -lgtest -lprotobuf -lsqlite3 -lpthread

# 生成的目标执行文件
TARGET = host_test

# 源文件 (必须把 protobuf 生成的 .cc 文件一起编译进去)
SRCS = host_test.cpp ../../mqcommon/msg.pb.cc

$(TARGET): $(SRCS)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LIBS)

.PHONY: clean
clean:
	rm -f $(TARGET)
	rm -rf ./data/