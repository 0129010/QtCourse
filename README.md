# QtCourse

《Qt 应用程序开发》课程实验代码。每个实验目录内都有各自说明、源码与运行截图。

## 实验目录

| 实验 | 目录 | 内容 |
| --- | --- | --- |
| 实验一 | `Lab1-Calculator` | 简易计算器（界面布局、信号与槽） |
| 实验二 | `Lab2-TextEditor` | 文本编辑器（菜单栏、工具栏、文件读写、查找替换） |
| 实验三 | `Lab3-HospitalManagement` | 医院诊疗系统用户信息管理（QtSQL + View-Model + MVC） |
| 实验四 | `Lab4-MultithreadChat` | 多线程多用户聊天室（QTcpServer/QTcpSocket、JSON、QThreadPool、广播与私聊） |

## 实验四说明

`Lab4-MultithreadChat` 使用 qmake 的 subdirs 工程，服务器与客户端是两个独立可执行程序。
服务器采用 `QThreadPool` 解析客户端 JSON 报文，套接字读写始终留在主线程；同一连接内
消息按顺序处理，不同连接可以并发。支持广播、私聊、在线列表同步、异常断开清理、
服务器启停状态显示、日志文件输出，以及服务器重启后的客户端重连。

构建与测试方法、报文协议、线程模型见 [Lab4-MultithreadChat/README.md](Lab4-MultithreadChat/README.md)。
