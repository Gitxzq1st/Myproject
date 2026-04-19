#ifndef __M_MATCHER_H__
#define __M_MATCHER_H__

#include "helper.hpp"
#include "online.hpp"
#include "db.hpp"
#include "room.hpp"
#include <list>
#include <mutex>
#include <condition_variable>

template <class T>
class match_queue
{
public:
    int size()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return list_.size();
    }

    bool empty()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return list_.empty();
    }

    void wait_for_two()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        // 只有当 list_.size() >= 2 时才会被唤醒往下走，否则一直卡在 wait 释放锁睡觉
        cond_.wait(lock, [this]()
                   { return list_.size() >= 2; });
    }

    // 入队数据
    void push(const T &data)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        list_.push_back(data);
        // 添加完数据要唤醒线程看阻塞条件是否被解除
        cond_.notify_all();
    }

    // 出队数据
    bool pop(T &data)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (list_.empty() == true)
        {
            return false;
        }
        data = list_.front();
        list_.pop_front();
        return true;
    }

    // 移除指定数据
    void remove(T &data)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        list_.remove(data);
    }

private:
    // 用链表是因为有删除队列中数据的情况，用户取消匹配
    std::list<T> list_;
    std::mutex mutex_;
    // 阻塞消费者，两个及以上的用户才能创建房间
    std::condition_variable cond_;
};

class matcher
{
public:
    matcher(room_manager *rm, user_table *ut, online_manager *om)
        : rm_(rm), ut_(ut), om_(om) // 先赋值依赖指针
    {
        // 然后再启动线程
        th_normal_ = std::thread(&matcher::th_normal_entry, this);
        th_high_ = std::thread(&matcher::th_high_entry, this);
        th_super_ = std::thread(&matcher::th_super_entry, this);
    }

    bool add(uint64_t uid)
    {
        // 1.根据用户ID，获取玩家分数信息
        Json::Value user;
        bool ret = ut_->select_by_id(uid, user);
        if (ret == false)
        {
            DLOG("获取玩家:%ld信息失败！", uid);
            return false;
        }
        int score = user["score"].asInt();
        // 2.根据分数添加到不同的队列
        if (score < 2000)
        {
            q_normal_.push(uid);
        }
        else if (score >= 2000 && score < 3000)
        {
            q_high_.push(uid);
        }
        else
        {
            q_super_.push(uid);
        }

        return true;
    }

    bool del(uint64_t uid)
    {
        // 1.根据用户ID，获取玩家分数信息
        Json::Value user;
        bool ret = ut_->select_by_id(uid, user);
        if (ret == false)
        {
            DLOG("获取玩家:%ld信息失败！", uid);
            return false;
        }
        int score = user["score"].asInt();
        // 2. 添加到指定的队列中
        if (score < 2000)
        {
            q_normal_.remove(uid);
        }
        else if (score >= 2000 && score < 3000)
        {
            q_high_.remove(uid);
        }
        else
        {
            q_super_.remove(uid);
        }
        return true;
    }

private:
    
    void handle_match(match_queue<uint64_t> &mq)
    {
        while (1)
        {
            //1. 判断队列人数是否大于2，<2则阻塞等待
            mq.wait_for_two();
            // 2. 走下来代表人数够了，出队两个玩家
            uint64_t uid1, uid2;
            bool ret = mq.pop(uid1);
            if (ret == false)
            {
                continue;
            }
            ret = mq.pop(uid2);
            if (ret == false)
            {
                this->add(uid1);
                continue;
            }
            // 3. 校验两个玩家是否在线，如果有人掉线，则要把另一个人重新添加入队列
            wsserver_t::connection_ptr conn1 = om_->get_conn_from_hall(uid1);
            if (conn1.get() == nullptr)
            {
                this->add(uid2);
                continue;
            }
            wsserver_t::connection_ptr conn2 = om_->get_conn_from_hall(uid2);
            if (conn2.get() == nullptr)
            {
                this->add(uid1);
                continue;
            }
            // 4. 为两个玩家创建房间，并将玩家加入房间中
            room_ptr rp = rm_->create_room(uid1, uid2);
            if (rp.get() == nullptr)
            {
                this->add(uid1);
                this->add(uid2);
                continue;
            }
            // 5. 对两个玩家进行响应
            Json::Value resp;
            resp["optype"] = "match_success";
            resp["result"] = true;
            std::string body;
            json_helper::serialize(resp, body);
            conn1->send(body);
            conn2->send(body);
        }
    }
    void th_normal_entry() { return handle_match(q_normal_); }
    void th_high_entry() { return handle_match(q_high_); }
    void th_super_entry() { return handle_match(q_super_); }

private:
    // 3个匹配队列
    /*普通选手匹配队列*/
    match_queue<uint64_t> q_normal_;
    /*高手匹配队列*/
    match_queue<uint64_t> q_high_;
    /*大神匹配队列*/
    match_queue<uint64_t> q_super_;
    /*对应三个匹配队列的处理线程*/
    std::thread th_normal_;
    std::thread th_high_;
    std::thread th_super_;

    room_manager *rm_;   // 匹配成功创建房间
    user_table *ut_;     // 获取用户分数数据
    online_manager *om_; // 获取用户在线情况
};

#endif
