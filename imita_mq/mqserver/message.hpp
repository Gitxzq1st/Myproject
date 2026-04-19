#ifndef __M_MESSAGE_H__
#define __M_MESSAGE_H__
#include "../mqcommon/log.hpp"
#include "../mqcommon/helper.hpp"
#include "../mqcommon/msg.pb.h"
#include <iostream>
#include <string>
#include <unordered_map>
#include <mutex>
#include <memory>
#include <list>
#include <utility>

namespace xzqmq
{
#define DATAFILE_SUBFIX ".mqd"
#define TMPFILE_SUBFIX ".mqd.tmp"

    using MessagePtr = std::shared_ptr<xzqmq::Message>;

    class MessageMapper
    {
    public:
        MessageMapper(std::string &basedir, const std::string &qname) : qname_(qname)
        {
            if (basedir.back() != '/')
            {
                basedir.push_back('/');
            }
            datafile_ = basedir + qname + DATAFILE_SUBFIX;
            tmpfile_ = basedir + qname + TMPFILE_SUBFIX;
            assert(FileHelper::createDirectory(basedir));
            createMsgFile();
        }

        bool createMsgFile()
        {
            // 队列数据文件已经存在的话，就不能重新创建了
            if (FileHelper(datafile_).exists() == true)
            {
                return true;
            }
            bool ret = FileHelper::createFile(datafile_);
            if (ret == false)
            {
                DLOG("创建队列数据文件%s失败！", datafile_.c_str());
                return false;
            }
            return true;
        }

        void removeMsgFile()
        {
            FileHelper::removeFile(datafile_);
            FileHelper::removeFile(tmpfile_);
        }

        bool insert(MessagePtr &msg)
        {
            return insert(datafile_, msg);
        }

        bool remove(const MessagePtr &msg)
        {
            // 1.将msg中的有效标志位valid置为'0' mutable_payload表示可修改
            msg->mutable_payload()->set_valid("0");
            // 2.对msg进行序列化，  此时不是要删除数据吗，为什么还要序列化
            std::string body = msg->payload().SerializeAsString();
            if (body.size() != msg->length())
            {
                DLOG("不能修改文件中的数据信息，因为新生成的数据与原数据长度不一致!");
                return false;
            }
            // 3. 将序列化后的消息，写入到数据在文件中的指定位置（覆盖原有的数据）
            FileHelper helper(datafile_);
            bool ret = helper.write(body.c_str(), msg->offset(), body.size());
            if (ret == false)
            {
                DLOG("向队列数据文件写入数据失败！");
                return false;
            }
            // DLOG("确认消息后，删除持久化消息成功：%s", msg->payload().body().c_str());
            return true;
        }

        // 垃圾回收  本质就是在识别文件中的有效的数据，然后进行重排
        std::list<MessagePtr> Garbage_Collection()
        {
            bool ret;
            std::list<MessagePtr> result;

            // 1.将有效数据加载到result中
            ret = load(result);
            if (ret == false)
            {
                DLOG("加载有效数据失败！\n");
                return result;
            }


            // 2.将有效数据序列化后存储到临时文件中
            FileHelper::createFile(tmpfile_); // 👈 确保即使没有有效数据，也会生成一个空的 tmp 文件
            for (auto &msg : result)
            {
                ret = insert(tmpfile_, msg);
                if (ret == false)
                {
                    DLOG("向临时文件写入消息数据失败！！");
                    return result;
                }
            }

            // 3.删除源文件
            ret = FileHelper::removeFile(datafile_);
            if (ret == false)
            {
                DLOG("删除源文件失败！");
                return result;
            }

            // 4. 修改临时文件名，为源文件名称
            ret = FileHelper(tmpfile_).rename(datafile_);
            if (ret == false)
            {
                DLOG("修改临时文件名称失败！");
                return result;
            }

            // 5. 返回新的有效数据
            return result;
        }

    private:
        bool load(std::list<MessagePtr> &result)
        {
            // 1.加载出文件中的所有有效数据 存储格式 4字节长度|数据|4字节长度|数据.....
            FileHelper helper(datafile_);
            size_t offset = 0;
            size_t msg_size = 0;          // 4字节数据中保存的后续有效载体数据的长度
            size_t fsize = helper.size(); // 文件总长度
            bool ret;
            while (offset < fsize)
            {
                ret = helper.read((char *)&msg_size, offset, sizeof(size_t));
                if (ret == false)
                {
                    DLOG("读取消息长度失败！");
                    return false;
                }
                std::string msg_body(msg_size, '\0');
                offset += sizeof(size_t);
                helper.read(&msg_body[0], offset, msg_size); // 读取指定长度的数据放入msg_body中
                if (ret == false)
                {
                    DLOG("读取消息数据失败！");
                    return false;
                }
                // 现在得到的是二进制数据，判断数据是否有效需要反序列化得到其中的valid
                MessagePtr msgp = std::make_shared<Message>();
                // msgp->ParseFromString(msg_body);
                msgp->mutable_payload()->ParseFromString(msg_body);

                // 跳过该数据的长度，读取下一份数据
                offset += msg_size;

                // 判断该数据是否还有效，无效数据直接跳过
                if (msgp->payload().valid() == "0")
                {
                    DLOG("加载到无效消息：%s", msgp->payload().body().c_str());
                    continue;
                }
                // 有效数据再做保留
                result.push_back(msgp);
                
            }
            return true;
        }

        bool insert(const std::string &filename, MessagePtr &msg)
        {
            // 新增数据都是添加在文件末尾的
            // 1. 进行消息的序列化，获取到格式化后的消息
            std::string body = msg->payload().SerializeAsString();
            // 2. 获取文件长度
            FileHelper helper(filename);
            size_t fsize = helper.size();  // 文件的长度
            size_t msg_size = body.size(); // 数据内容的长度

            // 3. 先写入4字节数据长度
            bool ret = helper.write((char *)&msg_size, fsize, sizeof(size_t)); // size_t就是4字节长度
            if (ret == false)
            {
                DLOG("向队列数据文件写入数据长度失败！");
                return false;
            }
            // 4.再写入数据内容
            ret = helper.write(body.c_str(), fsize + sizeof(size_t), body.size());
            if (ret == false)
            {
                DLOG("向队列数据文件写入数据失败！");
                return false;
            }
            // 4. 更新msg中的实际存储信息
            msg->set_offset(fsize + sizeof(size_t));
            msg->set_length(body.size());
            return true;
        }

    private:
        std::string qname_;
        std::string datafile_;
        std::string tmpfile_;
    };

    // 单队列消息调度器设计与实现
    // 以队列为基本单元对消息进行管理
    class QueueMessage
    {
    public:
        using ptr = std::shared_ptr<QueueMessage>;
        QueueMessage(std::string &basedir, const std::string &qname)
        :qname_(qname),
         valid_count_(0),
         total_count_(0),
         mapper_(basedir, qname) {}

        bool recovery()
        {
            // 恢复历史消息
            std::unique_lock<std::mutex> lock(mutex_);
            msgs_ = mapper_.Garbage_Collection();
            for (auto &msg : msgs_)
            {
                durable_msgs_.insert(std::make_pair(msg->payload().properties().id(), msg));
            }
            valid_count_ = total_count_ = msgs_.size();
            return true;
        }

        // 向该队列中插入消息，要判断持久化标志
        bool insert(const BasicProperties *bp, const std::string &body, bool queue_is_durable)
        {
            // 1.构造消息对象
            MessagePtr msg = std::make_shared<Message>();
            msg->mutable_payload()->set_body(body);
            if (bp != nullptr) // 消息本身存在基础属性信息
            {
                //只有队列持久化，消息才能持久化存储
                DeliveryMode mode = queue_is_durable ? bp->delivery_mode() : DeliveryMode::UNDURABLE;
                msg->mutable_payload()->mutable_properties()->set_id(bp->id());
                msg->mutable_payload()->mutable_properties()->set_delivery_mode(mode);
                msg->mutable_payload()->mutable_properties()->set_routing_key(bp->routing_key());
            }
            else // 需要我们自己进行信息属性的添加
            {
                //只有队列持久化，消息才能持久化存储
                DeliveryMode mode = queue_is_durable ? DeliveryMode::DURABLE : DeliveryMode::UNDURABLE;
                msg->mutable_payload()->mutable_properties()->set_id(UUIDHelper::uuid());
                msg->mutable_payload()->mutable_properties()->set_delivery_mode(mode);
                msg->mutable_payload()->mutable_properties()->set_routing_key("");
            }

            // 2.判断消息是否需要持久化存储
            std::unique_lock<std::mutex> lock(mutex_);
            if (msg->payload().properties().delivery_mode() == DeliveryMode::DURABLE)
            {
                msg->mutable_payload()->set_valid("1");
                // 3.如果需要，进行持久化存储
                bool ret = mapper_.insert(msg);
                if (ret == false)
                {
                    DLOG("持久化存储信息：%s 失败！", body.c_str());
                    return false;
                }
                valid_count_ += 1;
                total_count_ += 1;
                // 持久化消息哈希表也要更新
                durable_msgs_.insert(std::make_pair(msg->payload().properties().id(), msg));
            }

            // 4.内存的管理
            msgs_.push_back(msg);
            return true;
        }

        // 获取待推送消息，向订阅队列的消费者进行推送
        // 同时将该消息放入待确认哈希表中，等待被确认后在删除
        MessagePtr front()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (msgs_.empty())
            {
                return MessagePtr(); // 如果没有消息，直接返回空智能指针
            }
            MessagePtr msg = msgs_.front();
            msgs_.pop_front();
            waitack_msgs_.insert(make_pair(msg->payload().properties().id(), msg));
            return msg;
        }

        // 从该队列中删除指定的消息，要与磁盘文件保持一致
        // 并且每次删除进行条件判断，达到2000条以上数据且垃圾数据50%以上进行垃圾回收
        bool remove(const std::string &msg_id)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            // 1.从待确认队列中查找消息
            auto it = waitack_msgs_.find(msg_id);
            if (it == waitack_msgs_.end())
            {
                DLOG("没有找到要删除的消息：%s!", msg_id.c_str());
                return true;
            }
            // 2.根据消息持久化模式，决定是否删除磁盘中的持久化信息
            if (it->second->payload().properties().delivery_mode() == DeliveryMode::DURABLE)
            {
                mapper_.remove(it->second);
                durable_msgs_.erase(msg_id);
                valid_count_ -= 1;
                Garbage_Collection();
            }
            // 3.删除内存中的信息
            waitack_msgs_.erase(msg_id);

            return true;
        }

        size_t getable_count()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return msgs_.size();
        }

        size_t durable_count()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return durable_msgs_.size();
        }

        size_t total_count()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return total_count_;
        }

        size_t waitack_count()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            return waitack_msgs_.size();
        }

        void clear()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            mapper_.removeMsgFile();
            msgs_.clear();
            durable_msgs_.clear();
            waitack_msgs_.clear();
            valid_count_ = 0;
            total_count_ = 0;
        }

    private:
        // 数据总量大于2000，有效数量少于50%
        bool Garbage_Collection_Check()
        {
            if (total_count_ > 2000 && valid_count_ * 10 / total_count_ < 5)
            {
                return true;
            }
            return false;
        }

        void Garbage_Collection()
        {
            // 1. 进行垃圾回收，获取到垃圾回收后，有效的消息信息链表
            if (Garbage_Collection_Check() == false)
                return;
            // Garbage_Collection的返回值就是该队列新的有效数据集合的链表
            std::list<MessagePtr> msgs = mapper_.Garbage_Collection();
            for (auto &msg : msgs)
            {
                auto it = durable_msgs_.find(msg->payload().properties().id());
                if (it == durable_msgs_.end())
                {
                    DLOG("垃圾回收后，有一条持久化消息，在内存中没有进行管理!");
                    msgs_.push_back(msg); /// 做法：重新添加到推送链表的末尾
                    durable_msgs_.insert(std::make_pair(msg->payload().properties().id(), msg));
                    continue;
                }
                // 2. 更新每一条消息的实际存储位置
                it->second->set_offset(msg->offset());
                it->second->set_length(msg->length());
            }
            // 3. 更新当前的有效消息数量 & 总的持久化消息数量
            valid_count_ = total_count_ = msgs.size();
            return;
        }

    private:
        std::mutex mutex_;
        std::string qname_;
        size_t valid_count_;
        size_t total_count_;
        MessageMapper mapper_;
        std::list<MessagePtr> msgs_;                               // 待推送消息链表
        std::unordered_map<std::string, MessagePtr> durable_msgs_; // 持久化消息哈希表
        std::unordered_map<std::string, MessagePtr> waitack_msgs_; // 待确认消息哈希表
    };

    class MessageManager
    {
    public:
        using ptr = std::shared_ptr<MessageManager>;
        MessageManager(const std::string &basedir) : basedir_(basedir) {}

        // 创建叫做qname的消息队列
        // 此处的初始化就是不存在则创建，存在则直接返回
        // 在MessageManager中，操作的对象都是MessageQueue了
        void initQueueMessage(const std::string &qname)
        {
            QueueMessage::ptr qmp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = queue_msgs_.find(qname);
                if (it != queue_msgs_.end())
                {
                    return;
                } 
                qmp = std::make_shared<QueueMessage>(basedir_, qname);
                queue_msgs_.insert(std::make_pair(qname, qmp));
            }
            qmp->recovery();
        }

        void destroyQueueMessage(const std::string &qname)
        {
            QueueMessage::ptr qmp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = queue_msgs_.find(qname);
                if (it == queue_msgs_.end())
                {
                    return;
                }
                qmp = it->second;
                queue_msgs_.erase(it);
            }
            qmp->clear();
        }

        bool insert(const std::string &qname, BasicProperties *bp, const std::string &body,  bool queue_is_durable)
        {
            QueueMessage::ptr qmp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = queue_msgs_.find(qname);
                if (it == queue_msgs_.end())
                {
                    DLOG("向队列%s新增消息失败,没有找到消息管理句柄！", qname.c_str());
                    return false;
                }
                qmp = it->second;
            }
            return qmp->insert(bp, body, queue_is_durable);
        }

        MessagePtr front(const std::string &qname)
        {
            QueueMessage::ptr qmp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = queue_msgs_.find(qname);
                if (it == queue_msgs_.end())
                {
                    DLOG("获取队列%s队首消息失败：没有找到消息管理句柄!", qname.c_str());
                    return MessagePtr();
                }
                qmp = it->second;
            }
            return qmp->front();
        }

        void ack(const std::string &qname, const std::string &msg_id)
        {
            QueueMessage::ptr qmp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = queue_msgs_.find(qname);
                if (it == queue_msgs_.end())
                {
                    DLOG("确认队列%s消息%s失败：没有找到消息管理句柄!", qname.c_str(), msg_id.c_str());
                    return;
                }
                qmp = it->second;
            }
            qmp->remove(msg_id);
            return;
        }

        void clear()
        {
            std::unique_lock<std::mutex> lock(mutex_);
            for(auto& qmsgp : queue_msgs_)
            {
                qmsgp.second->clear();
            }
        }
        
        size_t getable_count(const std::string &qname)
        {
            QueueMessage::ptr qmp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = queue_msgs_.find(qname);
                if (it == queue_msgs_.end())
                {
                    DLOG("获取队列%s待推送消息数量失败：没有找到消息管理句柄!", qname.c_str());
                    return 0;
                }
                qmp = it->second;
            }
            return qmp->getable_count();
        }
        size_t total_count(const std::string &qname)
        {
            QueueMessage::ptr qmp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = queue_msgs_.find(qname);
                if (it == queue_msgs_.end())
                {
                    DLOG("获取队列%s总持久化消息数量失败：没有找到消息管理句柄!", qname.c_str());
                    return 0;
                }
                qmp = it->second;
            }
            return qmp->total_count();
        }
        size_t durable_count(const std::string &qname)
        {
            QueueMessage::ptr qmp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = queue_msgs_.find(qname);
                if (it == queue_msgs_.end())
                {
                    DLOG("获取队列%s有效持久化消息数量失败：没有找到消息管理句柄!", qname.c_str());
                    return 0;
                }
                qmp = it->second;
            }
            return qmp->durable_count();
        }
        size_t waitack_count(const std::string &qname)
        {
            QueueMessage::ptr qmp;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                auto it = queue_msgs_.find(qname);
                if (it == queue_msgs_.end())
                {
                    DLOG("获取队列%s待确认消息数量失败：没有找到消息管理句柄!", qname.c_str());
                    return 0;
                }
                qmp = it->second;
            }
            return qmp->waitack_count();
        }

    private:
        std::mutex mutex_;
        std::string basedir_;
        std::unordered_map<std::string, QueueMessage::ptr> queue_msgs_;
    };

}
#endif