#include "broker.hpp"

int main()
{
    xzqmq::Server server(8080, "./data/");
    server.start();
    return 0;
}