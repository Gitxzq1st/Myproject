#ifndef __M_SS_H__
#define __M_SS_H__
#include "helper.hpp"
#include <unordered_map>
#include <websocketpp/server.hpp>
#include <websocketpp/config/asio_no_tls.hpp>

typedef enum
{
    UNLOGIN,
    LOGIN
} ssstatu_;

class session
{
private:
    uint64_t ssid_;            // 标识符
    uint64_t uid_;             // session对应的用户ID
    ssstatu_ statu_;           // 用户状态：未登录，已登录
    wsserver_t::timer_ptr tp_; // session关联的定时器
    std::mutex mutex_;         // 保护session内部变量的锁
public:
    session(uint64_t ssid) : ssid_(ssid)
    {
        DLOG("SESSION %p 被创建！！", this);
    }
    ~session()
    {
        DLOG("SESSION %p 被释放！！", this);
    }
    uint64_t ssid()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return ssid_;
    }

    void set_statu(ssstatu_ statu)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        statu_ = statu;
    }

    void set_user(uint64_t uid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        uid_ = uid;
    }

    uint64_t get_user()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return uid_;
    }

    bool is_login()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return (statu_ == LOGIN);
    }

    void set_timer(const wsserver_t::timer_ptr &tp)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        tp_ = tp;
    }

    wsserver_t::timer_ptr get_timer()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return tp_;
    }
};

#define SESSION_TIMEOUT 30000
#define SESSION_FOREVER -1

using session_ptr = std::shared_ptr<session>;

class session_manager
{

public:
    session_manager(wsserver_t *srv) : nextssid_(1), server_(srv)
    {
        DLOG("session管理器初始化完毕！");
    }

    ~session_manager()
    {
        DLOG("session管理器即将销毁！");
    }

    session_ptr create_session(uint64_t uid, ssstatu_ statu)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        session_ptr ssp(new session(nextssid_));
        ssp->set_statu(statu);
        ssp->set_user(uid);
        session_.insert(std::make_pair(nextssid_, ssp));
        nextssid_++;
        return ssp;
    }

    session_ptr get_session_by_ssid(uint64_t ssid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        auto it = session_.find(ssid);
        if (it == session_.end())
        {
            return session_ptr();
        }
        return it->second;
    }

    void remove_session(uint64_t ssid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        session_.erase(ssid);
    }

    void set_session_expire_time(uint64_t ssid, int ms)
    {
        session_ptr ssp = get_session_by_ssid(ssid);
        if (ssp.get() == nullptr)
            return;

        wsserver_t::timer_ptr tp = ssp->get_timer();

        if (ms == SESSION_FOREVER)
        {
            if (tp.get() != nullptr)
            {
                // 取消旧定时器，回调中判断了 ec 会直接 return，不会移除 session
                tp->cancel();
                ssp->set_timer(wsserver_t::timer_ptr()); // 清空定时器指针
            }
        }
        else
        {
            if (tp.get() != nullptr)
            {
                tp->cancel(); // 重新计时前，先取消旧的
            }
            // 设置新的定时器
            wsserver_t::timer_ptr tmptp_ = server_->set_timer(ms,
                                                              [this, ssid](const std::error_code &ec)
                                                              {
                                                                  if (ec)
                                                                      return;
                                                                  this->remove_session(ssid);
                                                              });
            ssp->set_timer(tmptp_);
        }
    }

    // void set_session_expire_time(uint64_t ssid, int ms)
    // {
    //     // 依赖于websocketpp的定时器来完成session生命周期的管理。
    //     //  登录之后，创建session，session需要在指定时间无通信后删除
    //     //  但是进入游戏大厅，或者游戏房间，这个session就应该永久存在
    //     //  等到退出游戏大厅，或者游戏房间，这个session应该被重新设置为临时，在长时间无通信后被删除
    //     session_ptr ssp = getsession__byssid_(ssid);
    //     if (ssp.get() == nullptr)
    //     {
    //         return;
    //     }

    //     wsserver_t::timer_ptr tp = ssp->get_timer();

    //     if (tp.get() == nullptr && ms == SESSION_FOREVER)
    //     {
    //         // 1. 在session永久存在的情况下，设置永久存在
    //         return;
    //     }
    //     else if (tp.get() == nullptr && ms != SESSION_FOREVER)
    //     {
    //         // 2. 在session永久存在的情况下，设置指定时间之后被删除的定时任务
    //         wsserver_t::timer_ptr tmptp_ = server_->set_timer(ms,std::bind(&session_manager::removesession_, this, ssid));
    //         ssp->set_timer(tmptp_);
    //     }
    //     else if (tp.get() != nullptr && ms == SESSION_FOREVER)
    //     {
    //         // 3. 在session设置了定时删除的情况下，将session设置为永久存在
    //         // 删除定时任务--- stready_timer删除定时任务会导致任务直接被执行
    //         tp->cancel(); // 因为这个取消定时任务并不是立即取消的
    //         // 因此重新给session管理器中，添加一个session信息, 且添加的时候需要使用定时器，而不是立即添加
    //         ssp->set_timer(wsserver_t::timer_ptr()); // 将session关联的定时器设置为空
    //         server_->set_timer(0, std::bind(&session_manager::appendsession_, this, ssp));
    //     }
    //     else if (tp.get() != nullptr && ms != SESSION_FOREVER)
    //     {
    //         // 4. 在session设置了定时删除的情况下，将session重置删除时间。
    //         tp->cancel(); // 因为这个取消定时任务并不是立即取消的
    //         ssp->set_timer(wsserver_t::timer_ptr());
    //         server_->set_timer(0, std::bind(&session_manager::appendsession_, this, ssp));

    //         // 重新给session添加定时销毁任务
    //         wsserver_t::timer_ptr tmptp_ = server_->set_timer(ms,
    //                                                           std::bind(&session_manager::removesession_, this, ssp->ssid()));
    //         // 重新设置session关联的定时器
    //         ssp->set_timer(tmptp_);
    //     }
    // }

private:
    uint64_t nextssid_;
    std::mutex mutex_;
    std::unordered_map<uint64_t, session_ptr> session_;
    wsserver_t *server_;
};

#endif
