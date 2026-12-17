#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""实验四 聊天室：多客户端与异常场景自动化回归测试。

脚本直接启动真实的 chatserver.exe，用原始 TCP socket 模拟多个客户端，
按照协议发送 JSON 报文并核对服务器返回，覆盖 T1~T9：

  T1  3 个客户端同时在线
  T2  同一客户端连续发送 20 条广播，顺序一致、无重复无遗漏
  T3  客户端主动退出（logout）
  T4  客户端异常断开（SO_LINGER=0 强制 RST）
  T5  服务器停止后重新启动，新客户端可重新登录
  T6  3 个客户端各并发发送 20 条，三端均收到 60 条且每个发送者内部有序
  T7  重复昵称登录被拒绝
  T8  非法 JSON、未登录发言返回错误，连接保留
  T9  私聊只投递给发送者和接收者

用法（在仓库根目录或任意目录均可）：
  python tests/chat_protocol_test.py \
      --server build/deploy/chatserver.exe \
      --test-log docs/test-logs/protocol_test.txt \
      --server-log docs/test-logs/server-test.txt
"""

import argparse
import json
import os
import socket
import struct
import subprocess
import sys
import threading
import time
from datetime import datetime

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def now_text():
    return datetime.now().strftime("%Y-%m-%d %H:%M:%S")


class ChatClient:
    """一个只实现协议、不依赖 Qt 的测试客户端。"""

    def __init__(self, host, port, label="client"):
        self.label = label
        self.sock = socket.create_connection((host, port), timeout=5)
        self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.buffer = b""
        self.messages = []
        self.cond = threading.Condition()
        self.closed = False
        self.stop = False
        self.reader = threading.Thread(target=self._reader, daemon=True)
        self.reader.start()

    def _reader(self):
        self.sock.settimeout(0.2)
        while not self.stop:
            try:
                data = self.sock.recv(65536)
            except socket.timeout:
                continue
            except OSError:
                break
            if not data:
                break
            self.buffer += data
            while b"\n" in self.buffer:
                line, self.buffer = self.buffer.split(b"\n", 1)
                line = line.strip()
                if not line:
                    continue
                try:
                    obj = json.loads(line.decode("utf-8"))
                except Exception as exc:  # 协议错误也交给测试断言处理
                    obj = {"type": "__invalid__", "error": str(exc)}
                with self.cond:
                    self.messages.append(obj)
                    self.cond.notify_all()
        with self.cond:
            self.closed = True
            self.cond.notify_all()

    def send(self, obj):
        payload = json.dumps(obj, ensure_ascii=False,
                             separators=(",", ":")).encode("utf-8") + b"\n"
        self.sock.sendall(payload)

    def send_raw(self, data):
        self.sock.sendall(data)

    def login(self, name):
        self.send({"type": "login", "name": name})
        return self.wait_for(lambda m: m.get("type") == "login_ok",
                             desc="login_ok for %s" % name)

    def wait_for(self, predicate, timeout=6.0, desc=""):
        deadline = time.time() + timeout
        with self.cond:
            while True:
                for i, msg in enumerate(self.messages):
                    if predicate(msg):
                        return self.messages.pop(i)
                remaining = deadline - time.time()
                if remaining <= 0:
                    tail = self.messages[-6:]
                    raise TimeoutError("%s: 等待超时，最近收到 %s" %
                                       (desc or "message", tail))
                if self.closed and not self.messages:
                    raise ConnectionError("%s: 连接已关闭" % (desc or "message"))
                self.cond.wait(min(remaining, 0.2))

    def drain(self, seconds=0.25):
        time.sleep(seconds)
        with self.cond:
            out = self.messages[:]
            self.messages.clear()
            return out

    def close(self, abort=False):
        self.stop = True
        if abort:
            try:
                self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER,
                                     struct.pack("ii", 1, 0))
            except OSError:
                pass
        try:
            self.sock.close()
        except OSError:
            pass
        self.reader.join(timeout=1.0)


class TestRun:
    def __init__(self, test_log):
        self.test_log = test_log
        self.lines = []

    def log(self, text=""):
        line = "[%s] %s" % (now_text(), text) if text else ""
        self.lines.append(line)
        print(line)
        if self.test_log:
            with open(self.test_log, "a", encoding="utf-8") as fh:
                fh.write(line + "\n")

    def pass_(self, case, detail):
        self.log("PASS %s  %s" % (case, detail))

    def fail(self, case, detail):
        self.log("FAIL %s  %s" % (case, detail))


def wait_log_contains(path, needle, timeout=8.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if os.path.exists(path):
            with open(path, "r", encoding="utf-8", errors="replace") as fh:
                if needle in fh.read():
                    return True
        time.sleep(0.1)
    return False


def start_server(exe, port, log_path):
    if os.path.exists(log_path):
        os.remove(log_path)
    os.makedirs(os.path.dirname(os.path.abspath(log_path)), exist_ok=True)
    proc = subprocess.Popen([exe, "--port", str(port), "--autostart",
                             "--log-file", log_path])
    if not wait_log_contains(log_path, "启动成功"):
        proc.kill()
        raise RuntimeError("服务器未能启动，日志：%s" % log_path)
    return proc


def stop_server(proc):
    if proc is None:
        return
    proc.terminate()
    try:
        proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait(timeout=3)


def userlist_names(msg):
    return sorted(u.get("name") for u in msg.get("users", []))


def wait_userlist(client, expected, timeout=6.0):
    expected = sorted(expected)
    return client.wait_for(
        lambda m: m.get("type") == "userlist" and userlist_names(m) == expected,
        timeout=timeout,
        desc="userlist %s" % expected)


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def run_tests(server_exe, port, server_log, restart_log, run):
    clients = []
    proc = None
    proc2 = None
    try:
        proc = start_server(server_exe, port, server_log)
        run.log("服务器启动：%s，端口 %d" % (server_exe, port))

        # ---------------- T1 ----------------
        a = ChatClient("127.0.0.1", port, "A")
        b = ChatClient("127.0.0.1", port, "B")
        c = ChatClient("127.0.0.1", port, "C")
        clients += [a, b, c]
        a.login("张三")
        b.login("李四")
        c.login("王五")
        wait_userlist(a, ["张三", "李四", "王五"])
        wait_userlist(b, ["张三", "李四", "王五"])
        wait_userlist(c, ["张三", "李四", "王五"])
        run.pass_("T1", "3 个客户端同时在线，三端 userlist 均为 张三/李四/王五")

        # ---------------- T2 ----------------
        for cl in (a, b, c):
            cl.drain()
        texts = ["连续广播-%02d" % i for i in range(1, 21)]
        for text in texts:
            a.send({"type": "chat", "text": text})
        received = []
        for cl in (a, b, c):
            got = []
            for _ in range(20):
                msg = cl.wait_for(lambda m: m.get("type") == "chat",
                                  desc="20 条广播")
                got.append(msg.get("text"))
            extra = [m for m in cl.drain(0.5) if m.get("type") == "chat"]
            check(got == texts, "%s 收到的 20 条广播顺序不一致" % cl.label)
            check(not extra, "%s 收到多余广播：%s" % (cl.label, extra))
            received.append(got)
        check(all(x == texts for x in received), "三端广播内容不一致")
        run.pass_("T2", "张三连发 20 条，三端均收到 20 条且顺序完全一致，无重复")

        # ---------------- T3 ----------------
        for cl in (a, c):
            cl.drain()
        b.send({"type": "logout"})
        wait_userlist(a, ["张三", "王五"])
        wait_userlist(c, ["张三", "王五"])
        sys_a = a.wait_for(lambda m: m.get("type") == "system" and "李四" in m.get("text", ""),
                           desc="李四离开系统提示")
        check("离开了聊天室" in sys_a.get("text", ""), "缺少离开提示")
        b.close()
        run.pass_("T3", "李四主动 logout，其余两端 userlist 变为 张三/王五")

        # ---------------- T4 ----------------
        for cl in (a, c):
            cl.drain()
        c.close(abort=True)
        wait_userlist(a, ["张三"])
        sys_a = a.wait_for(lambda m: m.get("type") == "system" and "王五" in m.get("text", ""),
                           desc="王五异常断开提示")
        check("离开了聊天室" in sys_a.get("text", ""), "缺少异常离开提示")
        run.pass_("T4", "强制 RST 王五连接，张三在 6 秒内收到列表更新，服务器未崩溃")

        # ---------------- 新增 D / E，便于后续测试 ----------------
        d = ChatClient("127.0.0.1", port, "D")
        e = ChatClient("127.0.0.1", port, "E")
        clients += [d, e]
        d.login("赵六")
        e.login("孙八")
        wait_userlist(a, ["张三", "赵六", "孙八"])
        wait_userlist(d, ["张三", "赵六", "孙八"])
        wait_userlist(e, ["张三", "赵六", "孙八"])

        # ---------------- T6 ----------------
        for cl in (a, d, e):
            cl.drain()
        bursts = {
            "张三": ["并发-张三-%02d" % i for i in range(1, 21)],
            "赵六": ["并发-赵六-%02d" % i for i in range(1, 21)],
            "孙八": ["并发-孙八-%02d" % i for i in range(1, 21)],
        }
        threads = []
        for cl in (a, d, e):
            def sender(client=cl, name=(cl.label == "A" and "张三" or
                                        (cl.label == "D" and "赵六" or "孙八"))):
                for text in bursts[name]:
                    client.send({"type": "chat", "text": text})
            threads.append(threading.Thread(target=sender))
        for th in threads:
            th.start()
        for th in threads:
            th.join()

        expected_all = sorted(sum((v for v in bursts.values()), []))
        for cl in (a, d, e):
            got = []
            for _ in range(60):
                got.append(cl.wait_for(lambda m: m.get("type") == "chat",
                                       timeout=10.0,
                                       desc="并发 60 条").get("text"))
            check(sorted(got) == expected_all,
                  "%s 并发收到数量/内容不符，got=%d" % (cl.label, len(got)))
            for name, seq in bursts.items():
                own = [t for t in got if t.startswith("并发-" + name)]
                check(own == seq, "%s 中 %s 的消息顺序错误" % (cl.label, name))
            extra = [m for m in cl.drain(0.5) if m.get("type") == "chat"]
            check(not extra, "%s 并发测试后存在多余消息" % cl.label)
        run.pass_("T6", "三人各并发 20 条，三端均收到 60 条，同一发送者内部顺序正确")

        # ---------------- T9 ----------------
        for cl in (a, d, e):
            cl.drain()
        a.send({"type": "private", "to": "赵六", "text": "下课后一起吃饭"})
        pa = a.wait_for(lambda m: m.get("type") == "private",
                        desc="发送者私聊回显")
        pd = d.wait_for(lambda m: m.get("type") == "private",
                        desc="接收者私聊")
        check(pa.get("from") == "张三" and pa.get("to") == "赵六"
              and pa.get("text") == "下课后一起吃饭", "发送者回显内容错误")
        check(pd.get("from") == "张三" and pd.get("to") == "赵六"
              and pd.get("text") == "下课后一起吃饭", "接收者内容错误")
        leaked = [m for m in e.drain(0.5) if m.get("type") == "private"]
        check(not leaked, "第三方收到了私聊：%s" % leaked)
        run.pass_("T9", "张三→赵六私聊仅双方可见，孙八未收到私聊报文")

        # ---------------- T7 ----------------
        f = ChatClient("127.0.0.1", port, "F")
        clients.append(f)
        f.send({"type": "login", "name": "张三"})
        err = f.wait_for(lambda m: m.get("type") == "error",
                         desc="重复昵称错误")
        check("已被占用" in err.get("text", ""), "重复昵称错误提示不明确：%s" % err)
        f.close()
        run.pass_("T7", "第二个“张三”登录收到错误：%s" % err.get("text"))

        # ---------------- T8 ----------------
        g = ChatClient("127.0.0.1", port, "G")
        clients.append(g)
        g.send({"type": "chat", "text": "未登录发言"})
        err1 = g.wait_for(lambda m: m.get("type") == "error",
                          desc="未登录发言错误")
        check("请先登录" in err1.get("text", ""), "未登录提示错误：%s" % err1)
        g.send_raw(b"{bad json\n")
        err2 = g.wait_for(lambda m: m.get("type") == "error",
                          desc="非法 JSON 错误")
        check("JSON 解析失败" in err2.get("text", ""), "JSON 错误提示错误：%s" % err2)
        g.login("钱七")
        wait_userlist(a, ["张三", "赵六", "孙八", "钱七"])
        g.close()
        run.pass_("T8", "未登录发言与非法 JSON 都返回错误，连接保留并成功登录为钱七")

        # 关闭剩余客户端
        for cl in clients:
            try:
                cl.close()
            except Exception:
                pass
        clients.clear()

        # ---------------- T5 ----------------
        stop_server(proc)
        proc = None
        time.sleep(0.5)
        proc2 = start_server(server_exe, port, restart_log)
        h = ChatClient("127.0.0.1", port, "H")
        clients.append(h)
        h.login("周九")
        run.pass_("T5", "服务器停止后重新启动，新客户端周九可重新登录，服务恢复正常")
        h.close()
        clients.clear()
        stop_server(proc2)
        proc2 = None

        run.log("全部用例通过")
        return True
    except Exception as exc:
        run.fail("TEST", "%s: %s" % (type(exc).__name__, exc))
        return False
    finally:
        for cl in clients:
            try:
                cl.close(abort=True)
            except Exception:
                pass
        stop_server(proc)
        stop_server(proc2)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", default=os.path.join(
        ROOT, "build", "deploy", "chatserver.exe"))
    parser.add_argument("--port", type=int, default=8899)
    parser.add_argument("--test-log", default=os.path.join(
        ROOT, "docs", "test-logs", "protocol_test.txt"))
    parser.add_argument("--server-log", default=os.path.join(
        ROOT, "docs", "test-logs", "server-test.txt"))
    parser.add_argument("--restart-log", default=os.path.join(
        ROOT, "docs", "test-logs", "server-restart.txt"))
    args = parser.parse_args()

    server_exe = os.path.abspath(args.server)
    for path in (args.test_log, args.server_log, args.restart_log):
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    if os.path.exists(args.test_log):
        os.remove(args.test_log)

    run = TestRun(args.test_log)
    run.log("实验四 多线程聊天室 协议与并发测试")
    run.log("时间：%s" % now_text())
    run.log("Python：%s" % sys.version.split()[0])
    run.log("服务器：%s" % server_exe)
    run.log("端口：%d" % args.port)
    run.log("服务器日志：%s" % args.server_log)
    run.log("重启日志：%s" % args.restart_log)
    run.log("")

    ok = run_tests(server_exe, args.port, args.server_log,
                   args.restart_log, run)
    run.log("")
    run.log("总结：%s" % ("通过" if ok else "存在失败用例"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
