#ifndef __M_ONLINE_H__
#define __M_ONLINE_H__
#include "helper.hpp"
#include <mutex>
#include <unordered_map>

class online_manager
{
public:
    // websock连接建立的时候 才会加入游戏大厅和游戏房间在线管理
    void enter_hall(uint64_t uid, wsserver_t::connection_ptr &conn)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        // 使用 [] 可以保证如果已存在则覆盖旧连接（适用于断线重连场景）
        hall_user_[uid] = conn;
    }

    void enter_room(uint64_t uid, wsserver_t::connection_ptr &conn)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        room_user_[uid] = conn;
    }

    // websock连接断开的时候 才会移除游戏大厅和游戏房间在线管理
    void exit_hall(uint64_t uid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        hall_user_.erase(uid);
    }
    void exit_room(uint64_t uid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        room_user_.erase(uid);
    }

    // 判断指定用户是否在游戏大厅/游戏房间
    bool in_hall(uint64_t uid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        auto it = hall_user_.find(uid);
        if (it == hall_user_.end())
        {
            return false;
        }
        return true;
    }

    bool in_room(uint64_t uid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        auto it = room_user_.find(uid);
        if (it == room_user_.end())
        {
            return false;
        }
        return true;
    }

    // 通过用户ID在游戏大厅和房间用户管理中获取对用的通信连接
    wsserver_t::connection_ptr get_conn_from_hall(uint64_t uid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        auto it = hall_user_.find(uid);
        if (it == hall_user_.end())
        {
            return wsserver_t::connection_ptr();
        }
        return it->second;
    }

    wsserver_t::connection_ptr get_conn_from_room(uint64_t uid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        auto it = room_user_.find(uid);
        if (it == room_user_.end())
        {
            return wsserver_t::connection_ptr();
        }
        return it->second;
    }

private:
    std::mutex mutex_;
    std::unordered_map<uint64_t, wsserver_t::connection_ptr> hall_user_;
    std::unordered_map<uint64_t, wsserver_t::connection_ptr> room_user_;
};

#endif