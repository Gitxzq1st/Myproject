.PHONY: mqserver
CFLAG= -I../mqthird/include
LFLAG= -L../mqthird/lib -lgtest -lprotobuf -lsqlite3 -pthread -lmuduo_net -lmuduo_base -lz
mqserver:server.cc ../mqcommon/msg.pb.cc ../mqcommon/proto.pb.cc ../mqthird/include/muduo/proto/codec.cc
	g++ -std=c++11 $(CFLAG) $^ -o $@  $(LFLAG)