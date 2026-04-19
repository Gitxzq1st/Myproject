# 编译器设置
CXX = g++
CXXFLAGS = -std=c++11 -Wall -I./include -I../../mqcommon -I../../mqserver

# 链接库：gtest 相关库, pthread (gtest 依赖), protobuf (你的项目依赖)
LDFLAGS = -lgtest -lgtest_main -lpthread -lprotobuf

# 目标文件
TARGET = route_test
SRC = route_test.cpp

# 默认规则
all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDFLAGS)

.PHONY: clean run

clean:
	rm -f $(TARGET)

run: all
	./$(TARGET)