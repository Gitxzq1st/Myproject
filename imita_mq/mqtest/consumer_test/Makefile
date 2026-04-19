# 编译器与选项
CXX = g++
CXXFLAGS = -std=c++11 -Wall -I./include -I../../mqcommon -I../../mqserver

# 链接库：gtest 相关库, pthread, protobuf
LDFLAGS = -lgtest -lgtest_main -lpthread -lprotobuf

# 目标文件
TARGET = consumer_test
SRC = consumer_test.cpp

# 默认规则
all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDFLAGS)

.PHONY: clean run

clean:
	rm -f $(TARGET)

run: all
	./$(TARGET)