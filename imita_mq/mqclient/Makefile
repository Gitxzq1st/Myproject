.PHONY: publish_client consume_client
all:publish_client consume_client
publish_client : publish_client.cc ../mqcommon/proto.pb.cc ../mqcommon/msg.pb.cc ../mqthird/include/muduo/proto/codec.cc
	g++  -std=c++11 $^ -o $@ -I../mqthird/include -L../mqthird/lib  -lmuduo_net -lmuduo_base -pthread -lprotobuf -lz
consume_client : consume_client.cc ../mqcommon/proto.pb.cc ../mqcommon/msg.pb.cc ../mqthird/include/muduo/proto/codec.cc
	g++  -std=c++11 $^ -o $@ -I../mqthird/include -L../mqthird/lib  -lmuduo_net -lmuduo_base -pthread -lprotobuf -lz