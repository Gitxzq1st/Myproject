#注册用户
POST /reg HTTP/1.1
Connect-Type:application/json
Connect-Length:
{"username":" ","password":"  "}

#成功时的响应
HTTP/1.1 200 OK
Content-Type: application/json
Content-Length: 
{"result":true}

#失败时的响应
HTTP/1.1 400 Bad Request
Content-Type: application/json
Content-Length: 43
{"result":false, "reason":"    "}


#用户登录
POST /login HTTP/1.1
Content-Type: application/json
Content-Length: 32
{"username":"xiaobai", "password":"123123"}

#成功时的响应
HTTP/1.1 200 OK
Content-Type: application/json
Content-Length: 15
{"result":true}

#失败时的响应 
HTTP/1.1 400 Bad Request
Content-Type: application/json
Content-Length: 43
{"result":false, "reason": "用户名或密码错误"}



#获取客户端信息
GET /userinfo HTTP/1.1
Content-Type: application/json
Content-Length: 0

#成功时的响应
HTTP/1.1 200 OK
Content-Type: application/json
Content-Length: 58
{"id":1, "username":"xiaobai", "score":1000, "total_count":4, "win_count":2}

#失败时的响应
 HTTP/1.1 401 Unauthorized
Content-Type: application/json
Content-Length: 43
{"result":false, "reason": "用户还未登录"}


#进入游戏大厅请求
/* ws://localhost:9000/hall */
GET /hall HTTP/1.1
Connection: Upgrade
Upgrade: WebSocket

#回复
{
    "optype": "hall_ready",
    "uid": 0
}


#开始对战匹配
{
    "opytpe":"match_start"
}

#后台正确处理后回复
{
    "optype": "match_start", //表示成功加入匹配队列
    "result": true
}
#后台处理出错回复
{
    "optype": "match_start"
    "result": false,
    "reason": "具体原因...."
}

#匹配成功了给客户端的回复
{
    "optype": "match_success", //表示匹配成功
    "result": true
}


#停止对战匹配
{
    "opytpe":"match_stop"
}

#后台正确处理后回复
{
    "optype": "match_stop", 
    "result": true
}
#后台处理出错回复
{
    "optype": "match_start"
    "result": false,
    "reason": "具体原因...."
}



#进入游戏房间请求
/* ws://localhost:9000/room */
GET /room HTTP/1.1
Connection: Upgrade
Upgrade: WebSocket

#回复
{
    "optype": "room_ready",
    "room_id": 222,   //房间ID
    "self_id": 1,     //自身ID
    "white_id": 1,    //白棋ID 
    "black_id": 2,    //黑棋ID
}


#下棋请求
{
    "optype": "put_chess",  // put_chess表示当前请求是下棋操作
    "room_id": 222,         // room_id  表示当前动作属于哪个房间
    "uid": 1,               //当前的下棋操作是哪个用户发起的
    "row": 3,               //当前下棋位置的行号
    "col": 2                //当前下棋位置的列号
}

#失败响应
{
    "optype":"put_chess",
    "result":false,
    "reason":"各种原因....."
}

#成功响应
{
    "optype":"put_chess",
    "room_id":222.,
    "uid":1,
    "row":3,
    "col":2,
    "result":true,
    "reason":"对方掉线，不战而胜！" / "........",
    "winner":0         //0未分胜负，  非0 已分胜负，uid代表胜者 
}


#聊天请求
{
    "optype":"chat",
    "room_id":222,
    "uid":1,
    "message":"发送的消息"
}

#失败响应
{
    "optype":"chat",
    "result":false,
    "reason":"聊天失败的具体原因...."
}

#成功响应
{
    "optype":"chat",
    "result":true,
    "room_id":222,
    "uid":1,
    "message":"发送的消息"
}


