msg_test:msg_test.cpp ../mqcommon/msg.pb.cc
	g++ -g -std=c++11 $^ -o $@ -lgtest -lgtest_main -lprotobuf -lpthread

.PHONY:clean
clean:
	rm -rf  msg_test
