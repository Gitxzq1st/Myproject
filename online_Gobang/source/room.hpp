#ifndef __M_ROOM_H__
#define __M_ROOM_H__
#include "helper.hpp"
#include "log.hpp"
#include "online.hpp"
#include "db.hpp"

#define BOARD_ROW 15
#define BOARD_COL 15
#define CHESS_WHITE 1
#define CHESS_BLACK 2

typedef enum
{
    GAME_START,
    GAME_OVER
} room_statu;

class room
{
public:
    room(uint64_t room_id, user_table *tb_user, online_manager *online_user)
        : room_id_(room_id), statu_(GAME_START), player_count_(0), tb_user_(tb_user),
          online_user_(online_user), board_(BOARD_ROW, std::vector<int>(BOARD_COL, 0))
    {
        DLOG("%lu 房间创建成功!!!", room_id_);
    }
    ~room()
    {
        DLOG("%lu 房间销毁成功!!", room_id_);
    }

    // 获取房间id
    uint64_t id()
    {
        return room_id_;
    }

    // 获取房间状态
    room_statu statu()
    {
        return statu_;
    }

    // 获取房间玩家数量
    int player_count()
    {
        return player_count_;
    }

    // 添加白棋玩家
    void add_white_user(uint64_t uid)
    {
        white_id_ = uid;
        player_count_++;
        return;
    }
    // 获取白棋玩家uid

    uint64_t get_white_user()
    {
        return white_id_;
    }

    // 添加黑棋玩家
    void add_black_user(uint64_t uid)
    {
        black_id_ = uid;
        player_count_++;
        return;
    }

    // 获取黑棋玩家uid
    uint64_t get_black_user()
    {
        return black_id_;
    }

    // 处理下棋动作
    Json::Value handle_chess(Json::Value &req)
    {
        Json::Value json_resp = req;
        //  判断房间中两个玩家是否都在线，任意一个不在线，就是另一方胜利。
        int chess_row = req["row"].asInt();
        int chess_col = req["col"].asInt();
        uint64_t cur_uid = req["uid"].asUInt64();
        if (chess_row < 0 || chess_row >= BOARD_ROW || chess_col < 0 || chess_col >= BOARD_COL)
        {
            json_resp["result"] = false;
            json_resp["reason"] = "下棋位置非法（越界）！";
            return json_resp;
        }

        if (online_user_->in_room(white_id_) == false)
        {
            json_resp["result"] = true;
            json_resp["reason"] = "运气真好！对方掉线，不战而胜！";
            json_resp["winner"] = (Json::UInt64)black_id_;
            return json_resp;
        }
        if (online_user_->in_room(black_id_) == false)
        {
            json_resp["result"] = true;
            json_resp["reason"] = "运气真好！对方掉线，不战而胜！";
            json_resp["winner"] = (Json::UInt64)white_id_;
            return json_resp;
        }
        // 获取走棋位置，判断当前走棋是否合理（位置是否已经被占用）
        if (board_[chess_row][chess_col] != 0)
        {
            json_resp["result"] = false;
            json_resp["reason"] = "当前位置已经有了其他棋子！";
            return json_resp;
        }
        
        int cur_color = cur_uid == white_id_ ? CHESS_WHITE : CHESS_BLACK;
        board_[chess_row][chess_col] = cur_color;
        // 判断是否有玩家胜利（从当前走棋位置开始判断是否存在五星连珠）
        uint64_t winner_id = check_win(chess_row, chess_col, cur_color);
        if (winner_id != 0)
        {
            json_resp["reason"] = "五星连珠，战无敌！";
        }
        json_resp["result"] = true;
        json_resp["winner"] = (Json::UInt64)winner_id;
        return json_resp;
    }

    // 处理聊天动作
    Json::Value handle_chat(Json::Value &req)
    {
        Json::Value json_resp = req;
        // 检测消息中是否包含敏感词
        std::string msg = req["message"].asString();
        size_t pos = msg.find("垃圾");
        if (pos != std::string::npos)
        {
            json_resp["result"] = false;
            json_resp["reason"] = "消息中包含敏感词，不能发送！";
            return json_resp;
        }
        // 广播消息---返回消息
        json_resp["result"] = true;
        return json_resp;
    }

    // 处理玩家退出房间
    void handle_exit(uint64_t uid)
    {
        // 如果是下棋中退出，则对方胜利，否则下棋结束了退出，则是正常退出
        Json::Value json_resp;
        if (statu_ == GAME_START)
        {
            uint64_t winner_id = (Json::UInt64)(uid == white_id_ ? black_id_ : white_id_);
            json_resp["optype"] = "put_chess";
            json_resp["result"] = true;
            json_resp["reason"] = "对方掉线，不战而胜！";
            json_resp["room_id"] = (Json::UInt64)room_id_;
            json_resp["uid"] = (Json::UInt64)uid;
            json_resp["row"] = -1;
            json_resp["col"] = -1;
            json_resp["winner"] = (Json::UInt64)winner_id;
            uint64_t loser_id = winner_id == white_id_ ? black_id_ : white_id_;
            tb_user_->win(winner_id);online_user_
            tb_user_->lose(loser_id);
            statu_ = GAME_OVER;
            broadcast(json_resp);
        }
        // 房间中玩家数量--
        player_count_--;
        return;
    }
    // 总的请求处理函数，在函数内部，区分请求类型，根据不同的请求调用不同的处理函数，得到响应进行广播
    void handle_request(Json::Value &req)
    {
        // 1. 校验房间号是否匹配
        Json::Value json_resp;
        uint64_t room_id = req["room_id"].asUInt64();
        if (room_id != room_id_)
        {
            json_resp["optype"] = req["optype"].asString();
            json_resp["result"] = false;
            json_resp["reason"] = "房间号不匹配！";
            return broadcast(json_resp);
        }
        // 2. 根据不同的请求类型调用不同的处理函数
        // 2.1下棋
        if (req["optype"].asString() == "put_chess")
        {
            json_resp = handle_chess(req);
            if (json_resp["winner"].asUInt64() != 0)
            {
                uint64_t winner_id = json_resp["winner"].asUInt64();
                uint64_t loser_id = winner_id == white_id_ ? black_id_ : white_id_;
                tb_user_->win(winner_id);
                tb_user_->lose(loser_id);
                statu_ = GAME_OVER;
            }
        }
        else if (req["optype"].asString() == "chat")
        {
            json_resp = handle_chat(req);
        }
        else
        {
            json_resp["optype"] = req["optype"].asString();
            json_resp["result"] = false;
            json_resp["reason"] = "未知请求类型";
        }
        std::string body;
        json_helper::serialize(json_resp, body);
        DLOG("房间-广播动作: %s", body.c_str());
        return broadcast(json_resp);
    }

    /*将指定的信息广播给房间中所有玩家*/
    void broadcast(Json::Value &rsp)
    {
        // 1. 对要响应的信息进行序列化，将Json::Value中的数据序列化成为json格式字符串
        std::string body;
        json_helper::serialize(rsp, body);
        // 2. 获取房间中所有用户的通信连接
        // 3. 发送响应信息
        wsserver_t::connection_ptr wconn = online_user_->get_conn_from_room(white_id_);
        if (wconn.get() != nullptr)
        {
            wconn->send(body);
        }
        else
        {
            DLOG("房间-白棋玩家连接获取失败");
        }

        wsserver_t::connection_ptr bconn = online_user_->get_conn_from_room(black_id_);
        if (bconn.get() != nullptr)
        {
            bconn->send(body);
        }
        else
        {
            DLOG("房间-黑棋玩家连接获取失败");
        }
        return;
    }

private:
    bool five(int row, int col, int row_off, int col_off, int color)
    {
        // row和col是下棋位置，  row_off和col_off是偏移量，也是方向
        int count = 1;
        int search_row = row + row_off;
        int search_col = col + col_off;
        while (search_row >= 0 && search_row < BOARD_ROW &&
               search_col >= 0 && search_col < BOARD_COL &&
               board_[search_row][search_col] == color)
        {
            // 同色棋子数量++
            count++;
            // 检索位置继续向后偏移
            search_row += row_off;
            search_col += col_off;
        }
        search_row = row - row_off;
        search_col = col - col_off;
        while (search_row >= 0 && search_row < BOARD_ROW &&
               search_col >= 0 && search_col < BOARD_COL &&
               board_[search_row][search_col] == color)
        {
            // 同色棋子数量++
            count++;
            // 检索位置继续向后偏移
            search_row -= row_off;
            search_col -= col_off;
        }
        return (count >= 5);
    }
    uint64_t check_win(int row, int col, int color)
    {
        // 从下棋位置的四个不同方向上检测是否出现了5个及以上相同颜色的棋子（横行，纵列，正斜，反斜）
        if (five(row, col, 0, 1, color) ||
            five(row, col, 1, 0, color) ||
            five(row, col, -1, 1, color) ||
            five(row, col, -1, -1, color))
        {
            // 任意一个方向上出现了true也就是五星连珠，则设置返回值
            return color == CHESS_WHITE ? white_id_ : black_id_;
        }
        return 0;
    }

private:
    uint64_t room_id_;
    room_statu statu_;
    int player_count_;
    uint64_t white_id_;
    uint64_t black_id_;
    user_table *tb_user_;
    online_manager *online_user_;
    std::vector<std::vector<int>> board_;
};

using room_ptr = std::shared_ptr<room>;

class room_manager
{
public:
    /*初始化房间ID计数器*/
    room_manager(user_table *ut, online_manager *om) : next_rid_(1), tb_user_(ut), online_user_(om)
    {
        DLOG("房间管理模块初始化完毕！");
    }
    ~room_manager()
    {
        DLOG("房间管理模块即将销毁！");
    }

    // 为两个用户创建房间，并返回房间的智能指针管理对象
    room_ptr create_room(uint64_t uid1, uint64_t uid2)
    {
        // 两个用户在游戏大厅中进行对战匹配，匹配成功后创建房间
        // 1. 校验两个用户是否都还在游戏大厅中，只有都在才需要创建房间。
        if (online_user_->in_hall(uid1) == false)
        {
            DLOG("用户：%lu 不在大厅中，创建房间失败!", uid1);
            return room_ptr();
        }
        if (online_user_->in_hall(uid2) == false)
        {
            DLOG("用户：%lu 不在大厅中，创建房间失败!", uid2);
            return room_ptr();
        }
        // 2. 创建房间，将用户信息添加到房间中

        std::unique_lock<std::mutex> lock(mutex_);
        room_ptr rp(new room(next_rid_, tb_user_, online_user_));
        rp->add_white_user(uid1);
        rp->add_black_user(uid2);
        // 3. 将房间信息管理起来
        rooms_.insert(std::make_pair(next_rid_, rp));
        users_.insert(std::make_pair(uid1, next_rid_));
        users_.insert(std::make_pair(uid2, next_rid_));
        next_rid_++;
        // 4. 返回房间信息
        return rp;
    }
    /*通过房间ID获取房间信息*/
    room_ptr get_room_by_rid(uint64_t rid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        auto it = rooms_.find(rid);
        if (it == rooms_.end())
        {
            return room_ptr();
        }
        return it->second;
    }
    /*通过用户ID获取房间信息*/
    room_ptr get_room_by_uid(uint64_t uid)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        // 1. 通过用户ID获取房间ID
        auto uit = users_.find(uid);
        if (uit == users_.end())
        {
            return room_ptr();
        }
        uint64_t rid = uit->second;
        // 2. 通过房间ID获取房间信息
        auto rit = rooms_.find(rid);
        if (rit == rooms_.end())
        {
            return room_ptr();
        }
        return rit->second;
    }
    /*通过房间ID销毁房间*/
    void remove_room(uint64_t rid)
    {
        // 因为房间信息，是通过shared_ptr在rooms_中进行管理，因此只要将shared_ptr从rooms_中移除
        // 则shared_ptr计数器==0，外界没有对房间信息进行操作保存的情况下就会释放
        // 1. 通过房间ID，获取房间信息
        room_ptr rp = get_room_by_rid(rid);
        if (rp.get() == nullptr)
        {
            return;
        }
        // 2. 通过房间信息，获取房间中所有用户的ID
        uint64_t uid1 = rp->get_white_user();
        uint64_t uid2 = rp->get_black_user();
        // 3. 移除房间管理中的用户信息
        std::unique_lock<std::mutex> lock(mutex_);
        users_.erase(uid1);
        users_.erase(uid2);
        // 4. 移除房间管理信息
        rooms_.erase(rid);
    }

    /*删除房间中指定用户，如果房间中没有用户了，则销毁房间，用户连接断开时被调用*/
    void remove_room_user(uint64_t uid)
    {
        room_ptr rp = get_room_by_uid(uid);
        if (rp.get() == nullptr)
        {
            return;
        }
        // 处理房间中玩家退出动作
        rp->handle_exit(uid);
        // 房间中没有玩家了，则销毁房间
        if (rp->player_count() == 0)
        {
            remove_room(rp->id());
        }
        return;
    }

private:
    uint64_t next_rid_;
    std::mutex mutex_;
    user_table *tb_user_;
    online_manager *online_user_;
    std::unordered_map<uint64_t, room_ptr> rooms_;
    std::unordered_map<uint64_t, uint64_t> users_;
};

#endif