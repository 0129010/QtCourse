# 实验四：Qt 多线程聊天室

基于 `QTcpServer` / `QTcpSocket` 的多用户聊天室。服务器用 `QThreadPool` 解析 JSON 报文，
所有套接字读写都留在服务器主线程；支持广播、私聊、在线列表同步、断线清理、启停状态提示、
日志文件输出，以及客户端连接失败/掉线后的重新连接。客户端界面采用代码布局，不依赖 `.ui` 文件。

## 功能清单

| 模块 | 功能 |
| --- | --- |
| 服务器 | 指定端口监听、启动/停止状态显示、在线人数与用户列表（含每人消息数） |
| 服务器 | JSON 按行分帧、线程池解析、每个连接内消息串行处理，保证登录/发言顺序 |
| 服务器 | 广播消息（发送者也收到一份）、私聊定向转发并回显发送者、昵称查重 |
| 服务器 | 主动退出/异常断开统一清理；缓冲区上限、单条消息长度上限、非法报文提示 |
| 服务器 | 界面日志同步写入文件，便于测试与问题回溯（`--log-file`） |
| 客户端 | TCP 连接、登录、广播/私聊/退出、在线用户列表、消息按类型着色 |
| 客户端 | 连接被拒绝、地址错误、服务器断开、登录失败均有明确提示，可修改昵称后重试 |
| 客户端 | 服务器重启后可直接点击“连接”重新登录；进程异常结束后服务器仍可继续运行 |
| 测试 | `tests/chat_protocol_test.py` 自动验证 T1~T9，生成测试报告与服务器日志 |

## 目录结构

```
Lab4-MultithreadChat/
├── Lab4.pro                      # subdirs 根工程
├── server/                       # 服务器子项目
│   ├── server.pro
│   ├── main.cpp
│   ├── serverwindow.h/.cpp       # 端口、启停按钮、状态、在线列表、日志视图与日志文件
│   ├── chatserver.h/.cpp         # 监听、会话表、队列、线程池投递、广播与私聊路由
│   ├── clienttask.h/.cpp         # QRunnable 解析任务（JSON 解析与字段提取）
│   └── sessionregistry.h/.cpp    # QMutex 保护的在线统计
├── client/                       # 客户端子项目
│   ├── client.pro
│   ├── main.cpp
│   ├── chatsocket.h/.cpp         # 连接、分帧、JSON 编解码、错误信息映射
│   └── clientwindow.h/.cpp       # 界面、消息显示、用户列表、连接状态
├── tests/
│   └── chat_protocol_test.py     # 多客户端/并发/异常场景自动化回归
├── docs/
│   ├── screenshots/              # 运行截图
│   └── test-logs/                # 测试报告与服务器日志
└── README.md
```

## 构建

环境：Qt 5.12.12（MinGW 7.3 64 位套件）、qmake、Git。已在 Windows 10 64 位下构建验证。

```powershell
# 在工程根目录执行
qmake Lab4.pro
mingw32-make -j8
```

也可以用 Qt Creator 打开 `Lab4.pro` 构建。构建后通常得到：

```
build/server/release/chatserver.exe
build/client/release/chatclient.exe
```

运行时需要 Qt 的运行时库与平台插件。命令行运行可将 Qt 的 `bin` 目录加入 `PATH`，
或者使用 `windeployqt` 将两个 exe 及依赖部署到同一目录。截图与演示视频均使用部署后的
`chatserver.exe` / `chatclient.exe` 实际运行录制。

## 运行

1. 启动 `chatserver.exe`，默认端口 8888，点击“启动服务器”；
2. 启动多份 `chatclient.exe`，填写服务器地址、端口和不同昵称，点击“连接”；
3. 在输入框回车发送广播；在用户列表中选中对象并勾选“私聊选中用户”后发送私聊；
4. 关闭服务器、结束某个客户端进程或重启服务器，观察两端的状态提示与用户列表变化。

命令行辅助参数（便于测试与录屏）：

```
chatserver.exe [--port 8888] [--autostart] [--log-file server.log]
chatclient.exe [--nick 张三] [--host 127.0.0.1] [--port 8888] [--auto] [--plan "..."]
```

`--plan` 用于演示脚本，格式为 `秒|操作|参数`，多条用 `;` 分隔，操作包括 `chat`、
`private`、`select`、`drop`。

## 报文协议

一行一条 UTF-8 JSON，以 `\n` 结尾。

| type | 方向 | 字段 | 说明 |
| --- | --- | --- | --- |
| login | C→S | name | 登录，昵称长度 1~16，重复昵称被拒绝 |
| login_ok | S→C | id, name | 登录成功 |
| error | S→C | text | 登录失败、未登录发言、报文非法、私聊对象不在线等 |
| chat | C→S / S→C | text / from, text, time | 广播；服务器发送给全部在线用户 |
| private | C→S / S→C | to, text / from, to, text, time | 私聊；只发给目标与发送者 |
| userlist | S→C | users[{id,name,messages}] | 用户列表及累计消息数，变化后刷新 |
| system | S→C | text | 加入、离开等系统提示 |
| logout | C→S | 无 | 主动退出 |

## 线程与对象归属

- 所有 `QTcpSocket`、会话表和界面控件都属于服务器/客户端主线程，读写只在主线程进行。
- `ChatServer` 使用 `QThreadPool` 运行 `ParseTask`；每个连接维护一个待解析队列，同一连接
  一次只投递一个任务，处理结果通过 `Qt::QueuedConnection` 回传主线程后再投递下一条。
  这样多个客户端可以并发解析，而同一客户端的登录、连发消息不会乱序。
- `SessionRegistry` 保存每人消息数和最后活跃时间，内部用 `QMutex` 保护，供服务器线程与
  线程池工作线程安全访问。
- 线程池只在 `ParseTask::run()` 中做纯 JSON 解析与字段提取，不直接写套接字、不修改界面。

## 测试

构建并部署后，在工程根目录运行：

```powershell
python tests/chat_protocol_test.py `
  --server build/deploy/chatserver.exe `
  --port 8899
```

脚本会启动真实的 `chatserver.exe`，用原始 TCP socket 模拟多个客户端，完成：

| 编号 | 场景 |
| --- | --- |
| T1 | 3 个客户端同时在线，三端用户列表一致 |
| T2 | 张三连发 20 条广播，三端顺序一致、无重复 |
| T3 | 客户端主动 `logout`，用户列表减少 |
| T4 | 客户端强制 RST 异常断开，服务器继续运行 |
| T5 | 服务器停止后重新启动，新客户端可重新登录 |
| T6 | 3 个客户端各并发发送 20 条，三端均收到 60 条且各自内部有序 |
| T7 | 重复昵称登录被拒绝 |
| T8 | 非法 JSON、未登录发言返回错误，连接保留 |
| T9 | 私聊只给发送者和接收者，第三方不可见 |

测试结果与服务器日志见 `docs/test-logs/`。界面测试截图见 `docs/screenshots/`。
GUI 演示/测试日志中还记录了服务器“启动/停止”按钮和客户端手动重连的实测结果。

## 说明与限制

- 本实现没有心跳机制，掉线依赖 TCP 断开通知；
- 消息不做持久化，新成员看不到加入前的历史消息；
- 私聊仅支持在线用户；
- 所有连接仍由服务器单线程事件循环收发，线程池主要负责解析与状态统计，
  在数千连接的高并发场景下还需要进一步按连接分片或使用更高效的 IO 模型。
