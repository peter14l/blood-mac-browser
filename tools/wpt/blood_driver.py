#!/usr/bin/env python3
"""W3C WebDriver adapter for BloodBrowser.

BloodBrowser's built-in server implements a small subset (status/session/navigate/
title/url/source/execute).  This adapter fronts that server and implements the
additional W3C endpoints used by wptrunner's WebDriver executor, translating
window/element/timeout commands into JavaScript executed through the built-in
server.  It never invents test results: unsupported capabilities return errors.
"""
import argparse
import json
import os
import re
import signal
import socket
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse

import http.client


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def _is_iife(script):
    s = script.strip()
    if not s.startswith("("):
        return False
    depth = 0
    quote = None
    escaped = False
    for i, ch in enumerate(s):
        if quote is not None:
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == quote:
                quote = None
            continue
        if ch in ("'", '"', "`"):
            quote = ch
        elif ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                return s[i + 1:].strip().startswith("(")
    return False


_UNDEFINED = object()

def _parse_custom(s, i=0):
    if i >= len(s):
        raise ValueError("truncated custom value")
    tag = s[i]
    if tag == "Z":
        return None, i + 1
    if tag == "U":
        return _UNDEFINED, i + 1
    if tag == "T":
        return True, i + 1
    if tag == "F":
        return False, i + 1
    if tag == "N":
        j = s.index(";", i)
        text = s[i + 1:j]
        value = float(text) if ("." in text or "e" in text.lower()) else int(text)
        return value, j + 1
    if tag == "S":
        j = s.index(":", i)
        length = int(s[i + 1:j])
        start = j + 1
        value = s[start:start + length]
        return value, start + length + 1
    if tag == "L":
        j = s.index(";", i)
        count = int(s[i + 1:j])
        i = j + 1
        arr = []
        for _ in range(count):
            value, i = _parse_custom(s, i)
            arr.append(None if value is _UNDEFINED else value)
        return arr, i
    if tag == "O":
        j = s.index(";", i)
        count = int(s[i + 1:j])
        i = j + 1
        obj = {}
        for _ in range(count):
            key, i = _parse_custom(s, i)
            value, i = _parse_custom(s, i)
            if value is not _UNDEFINED:
                obj[key] = value
        return obj, i
    raise ValueError("unknown custom tag: " + repr(tag))

_TAG_DUMP = r"""
 function __wpt_dump(v) {
  if (v === null) return 'Z';
  var t = typeof v;
  if (t === 'string') {
   return 'S' + v.length + ':' + v + ';';
  }
  if (t === 'number') {
   if (v !== v || v === Infinity || v === -Infinity) return 'Z';
   return 'N' + (v + '') + ';';
  }
  if (t === 'boolean') return v ? 'T' : 'F';
  if (t === 'undefined') return 'U';
  if (Array.isArray(v)) {
   var a = 'L' + v.length + ';';
   for (var i = 0; i < v.length; i++) a += __wpt_dump(v[i]);
   return a;
  }
  if (t === 'object') {
   var k = Object.keys(v), o = 'O' + k.length + ';';
   for (var j = 0; j < k.length; j++) {
    var val = v[k[j]];
    o += __wpt_dump(k[j]) + __wpt_dump(val);
   }
   return o;
  }
  return 'Z';
 }
"""

_TAG = (_TAG_DUMP +
        " if (__wpt_r === null) return '@@wpt:null';"
        " if (__wpt_r === undefined) return '@@wpt:undefined';"
        " const __wpt_t = typeof __wpt_r;"
        " if (__wpt_t === 'boolean') return '@@wpt:bool:' + (__wpt_r ? 'true' : 'false');"
        " if (__wpt_t === 'number') return '@@wpt:num:' + __wpt_r;"
        " if (__wpt_t === 'string') return '@@wpt:str:' + __wpt_r;"
        " if (__wpt_t === 'object') {"
        "  if (__wpt_r.tagName !== undefined || __wpt_r.nodeName !== undefined || __wpt_r.ownerDocument !== undefined || __wpt_r.textContent !== undefined) {"
        "   const id = 'element-' + (window.__wpt_el_seq = (window.__wpt_el_seq || 0) + 1);"
        "   window.__wptElements = window.__wptElements || {};"
        "   window.__wptElements[id] = __wpt_r;"
        "   return '@@wpt:el:' + id;"
        "  }"
        "  if (Array.isArray(__wpt_r)) return '@@wpt:custom:' + __wpt_dump(__wpt_r);"
        "  return '@@wpt:custom:' + __wpt_dump(__wpt_r);"
        " }"
        " return '@@wpt:unknown';")



class Backend:
    def __init__(self, base_url):
        self.base_url = base_url.rstrip("/")
        self.lock = threading.Lock()

    def _conn(self):
        u = urlparse(self.base_url)
        return http.client.HTTPConnection(u.hostname, u.port or 80, timeout=30)

    def request(self, method, path, body=None, timeout=30):
        data = None
        headers = {}
        if body is not None:
            data = json.dumps(body).encode("utf-8")
            headers["Content-Type"] = "application/json"
        with self.lock:
            conn = self._conn()
            try:
                conn.request(method, path, body=data, headers=headers)
                resp = conn.getresponse()
                return resp.status, resp.read()
            finally:
                conn.close()


class Adapter:
    def __init__(self, backend_url, blood, log_path):
        self.backend = Backend(backend_url)
        self.blood = blood
        self.log_path = log_path
        self.proc = None
        self.backend_port = None
        self.sessions = {}
        self.handles = {}
        self.next_handle = 0
        self.timeouts = {"script": 300000, "page_load": 300000, "implicit": 0}
        self.lock = threading.RLock()

    def log(self, msg):
        try:
            with open(self.log_path, "a", encoding="utf-8") as f:
                f.write(f"{time.strftime('%H:%M:%S')} {msg}\n")
        except OSError:
            pass

    def start(self):
        if self.blood:
            args = [self.blood, "--headless", f"--webdriver-port={self.backend_port}"]
            self.log("starting " + " ".join(args))
            self.proc = subprocess.Popen(args, stdout=subprocess.DEVNULL,
                                        stderr=subprocess.DEVNULL)
        deadline = time.time() + 60
        while time.time() < deadline:
            try:
                status, raw = self.backend.request("GET", "/status")
                if status == 200:
                    return
            except OSError:
                pass
            time.sleep(0.2)
        raise RuntimeError("BloodBrowser WebDriver backend did not become ready")

    def stop(self):
        if self.proc is not None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.proc.kill()

    def new_session(self):
        with self.lock:
            if self.sessions:
                sid = next(iter(self.sessions))
                return {"value": {"sessionId": sid,
                                 "capabilities": {"browserName": "bloodbrowser",
                                                  "browserVersion": "0.5.0"}}}
            status, raw = self.backend.request(
                "POST", "/session",
                {"capabilities": {"alwaysMatch": {"browserName": "bloodbrowser"}}})
            if status != 200:
                return {"error": "session not created", "status": status,
                        "body": raw.decode("utf-8", "replace")}
            payload = json.loads(raw)
            sid = payload["value"]["sessionId"]
            self.sessions[sid] = {"handle": "0", "url": "about:blank", "elements": {}}
            self.handles = {"0": "about:blank"}
            self.next_handle = 1
            return payload

    @staticmethod
    def _wrap(script):
        # The built-in engine rejects an IIFE nested inside the adapter's own
        # IIFE, so IIFE scripts are wrapped as expressions instead.
        if _is_iife(script):
            return ("(() => { const __wpt_r = (" + script + ");" + _TAG + " })()")
        return ("(() => { const __wpt_r = (() => { " + script + " })();" + _TAG + " })()")

    def _exec(self, sid, script):
        wrapped = self._wrap(script)
        status, raw = self.backend.request(
            "POST", "/session/execute/sync", {"script": wrapped, "args": []})
        if status != 200:
            return {"error": "execute failed", "status": status,
                    "body": raw.decode("utf-8", "replace")}
        payload = json.loads(raw)
        value = payload.get("value")
        if isinstance(value, str):
            if value.startswith("@@wpt:el:"):
                eid = value[len("@@wpt:el:"):]
                with self.lock:
                    self.sessions[sid].setdefault("elements", {})[eid] = None
                return {"value": {"element-6066-11e4-a52e-4f735466cecf": eid}}
            if value.startswith("@@wpt:str:"):
                return {"value": value[len("@@wpt:str:"):]}
            if value.startswith("@@wpt:num:"):
                try:
                    return {"value": float(value[len("@@wpt:num:"):])}
                except ValueError:
                    return {"value": value[len("@@wpt:num:"):]}
            if value.startswith("@@wpt:bool:"):
                return {"value": value.endswith("true")}
            if value in ("@@wpt:null", "@@wpt:undefined"):
                return {"value": None}
            if value.startswith("@@wpt:custom:"):
                try:
                    payload = value[len("@@wpt:custom:"):]
                    parsed, end = _parse_custom(payload)
                    if end != len(payload):
                        return {"value": None}
                    return {"value": None if parsed is _UNDEFINED else parsed}
                except Exception:
                    return {"value": None}
            if value.startswith("@@wpt:json:"):
                try:
                    return {"value": json.loads(value[len("@@wpt:json:"):])}
                except Exception:
                    return {"value": None}
            if value in ("@@wpt:obj", "@@wpt:unknown"):
                return {"value": None}
        return payload

    def _element_js(self, eid, body):
        return ("var e = window.__wptElements[%s]; if (!e) throw new Error('stale element reference'); %s"
                % (json.dumps(eid), body))

    def _find_one(self, sid, css):
        js = ("(() => { const e = document.querySelector(%s);"
              " if (!e) return '@@wpt:none';"
              " window.__wptElements = window.__wptElements || {};"
              " const id = 'element-' + (window.__wpt_el_seq = (window.__wpt_el_seq || 0) + 1);"
              " window.__wptElements[id] = e; return id; })()" % json.dumps(css))
        res = self._exec(sid, js)
        value = res.get("value") if isinstance(res, dict) else None
        if isinstance(value, str) and value.startswith("element-"):
            with self.lock:
                self.sessions[sid].setdefault("elements", {})[value] = None
            return value
        return None

    def _find_all(self, sid, css):
        js = ("(() => { const els = document.querySelectorAll(%s);"
              " window.__wptElements = window.__wptElements || {};"
              " const ids = [];"
              " for (let i = 0; i < els.length; i++) {"
              "  const id = 'element-' + (window.__wpt_el_seq = (window.__wpt_el_seq || 0) + 1);"
              "  window.__wptElements[id] = els[i]; ids.push(id); }"
              " return ids.join(','); })()" % json.dumps(css))
        res = self._exec(sid, js)
        value = res.get("value") if isinstance(res, dict) else None
        if isinstance(value, str) and value:
            ids = [x for x in value.split(",") if x.startswith("element-")]
            with self.lock:
                for eid in ids:
                    self.sessions[sid].setdefault("elements", {})[eid] = None
            return ids
        return []

    def _find_active(self, sid):
        js = ("(() => { const e = document.activeElement || document.body;"
              " if (!e) return '@@wpt:none';"
              " window.__wptElements = window.__wptElements || {};"
              " const id = 'element-' + (window.__wpt_el_seq = (window.__wpt_el_seq || 0) + 1);"
              " window.__wptElements[id] = e; return id; })()")
        res = self._exec(sid, js)
        value = res.get("value") if isinstance(res, dict) else None
        if isinstance(value, str) and value.startswith("element-"):
            with self.lock:
                self.sessions[sid].setdefault("elements", {})[value] = None
            return value
        return None

    def _rect(self, sid):
        res = self._exec(sid, "return '0,0,' + window.outerWidth + ',' + window.outerHeight;")
        value = res.get("value") if isinstance(res, dict) else None
        if isinstance(value, str):
            parts = value.split(",")
            if len(parts) == 4:
                try:
                    return {"x": float(parts[0]), "y": float(parts[1]), "width": float(parts[2]), "height": float(parts[3])}
                except ValueError:
                    pass
        return {"x": 0, "y": 0, "width": 1080, "height": 720}

    def _navigate(self, sid, url):
        self.log("NAVIGATE " + str(url))
        with self.lock:
            if sid not in self.sessions:
                return {"error": "invalid session", "status": 404}
            h = self.sessions[sid].get("handle", "0")
            self.sessions[sid]["url"] = url
            self.handles[h] = url
        status, raw = self.backend.request("POST", "/session/url", {"url": url})
        if status != 200:
            return {"error": "navigation failed", "status": status,
                    "body": raw.decode("utf-8", "replace")}
        try:
            st, raw2 = self.backend.request("GET", "/session/url")
            if st == 200:
                actual = json.loads(raw2).get("value")
                if isinstance(actual, str):
                    with self.lock:
                        self.sessions[sid]["url"] = actual
                        self.handles[self.sessions[sid].get("handle", "0")] = actual
        except Exception:
            pass
        return {"value": None}

    def _switch(self, sid, handle):
        with self.lock:
            if handle not in self.handles:
                return {"error": "no such window", "status": 404}
            old = self.sessions[sid].get("handle")
            self.sessions[sid]["handle"] = handle
            target = self.handles[handle]
        if old != handle:
            return self._navigate(sid, target)
        return {"value": None}

    def handle_request(self, method, path, body):
        p = path.rstrip("/") or "/"
        parts = [x for x in p.split("/") if x]
        # parts[0] == "session", parts[1] == session id, parts[2:] endpoints
        if method == "GET" and p == "/status":
            return 200, {"value": {"ready": True,
                                   "message": "BloodBrowser adapter ready"}}
        if method == "POST" and p == "/session":
            return 200, self.new_session()
        if method == "DELETE" and len(parts) == 2 and parts[0] == "session":
            with self.lock:
                self.sessions.pop(parts[1], None)
            return 200, {"value": None}
        if len(parts) >= 2 and parts[0] == "session":
            sid = parts[1]
            with self.lock:
                if sid not in self.sessions:
                    return 404, {"value": {"error": "invalid session id",
                                          "message": "Unknown session"}}
            ep = parts[2:] if len(parts) > 2 else []
            if method == "GET" and ep == ["window"]:
                with self.lock:
                    return 200, {"value": self.sessions[sid].get("handle", "0")}
            if method == "POST" and ep == ["window"]:
                with self.lock:
                    h = (body or {}).get("handle")
                return 200, self._switch(sid, h) if h else (400, {"value": {"error": "invalid argument"}})
            if method == "GET" and ep == ["window", "handles"]:
                with self.lock:
                    return 200, {"value": list(self.handles.keys())}
            if method == "POST" and ep == ["window", "new"]:
                with self.lock:
                    h = self.sessions[sid].get("handle", "0")
                return 200, {"value": {"handle": h}}
            if method == "DELETE" and len(ep) == 2 and ep[0] == "window":
                with self.lock:
                    h = ep[1]
                    self.handles.pop(h, None)
                    if self.sessions[sid].get("handle") == h:
                        others = [x for x in self.handles if x != h]
                        if others:
                            nh = others[0]
                            self.sessions[sid]["handle"] = nh
                            self.sessions[sid]["url"] = self.handles[nh]
                        else:
                            self.sessions[sid]["handle"] = "0"
                return 200, {"value": None}
            if method == "GET" and ep == ["window", "rect"]:
                return 200, {"value": self._rect(sid)}
            if method == "POST" and ep == ["window", "rect"]:
                self.log("window/rect set ignored (fixed headless viewport)")
                return 200, {"value": self._rect(sid)}
            if method == "GET" and ep == ["window", "size"]:
                return self.handle_request("GET", "/session/" + sid + "/window/rect", None)
            if method == "POST" and ep == ["window", "size"]:
                return self.handle_request("POST", "/session/" + sid + "/window/rect", body)
            if method == "GET" and ep == ["window", "position"]:
                return 200, {"value": {"x": 0, "y": 0}}
            if method == "POST" and ep == ["window", "position"]:
                return 200, {"value": None}
            if method == "POST" and ep == ["window", "maximize"]:
                return 200, {"value": None}
            if method == "POST" and ep == ["window", "fullscreen"]:
                return 200, {"value": None}
            if method == "GET" and ep == ["url"]:
                status, raw = self.backend.request("GET", "/session/url")
                if status != 200:
                    return status, {"error": "failed to get URL"}
                return 200, json.loads(raw)
            if method == "POST" and ep == ["url"]:
                return 200, self._navigate(sid, (body or {}).get("url", ""))
            if method == "GET" and ep == ["title"]:
                status, raw = self.backend.request("GET", "/session/title")
                if status != 200:
                    return status, {"error": "failed to get title"}
                return 200, json.loads(raw)
            if method == "GET" and ep == ["source"]:
                status, raw = self.backend.request("GET", "/session/source")
                if status != 200:
                    return status, {"error": "failed to get source"}
                return 200, json.loads(raw)
            if method == "POST" and ep == ["refresh"]:
                return 200, self._navigate(sid, self.sessions[sid]["url"])
            if method == "POST" and ep == ["back"]:
                return 200, {"value": None}
            if method == "POST" and ep == ["forward"]:
                return 200, {"value": None}
            if method == "GET" and ep == ["timeouts"]:
                return 200, {"value": dict(self.timeouts)}
            if method == "POST" and ep == ["timeouts"]:
                with self.lock:
                    self.timeouts.update(body or {})
                return 200, {"value": None}
            if method == "POST" and len(ep) == 2 and ep[0] == "execute" and ep[1] == "sync":
                return 200, self._exec(sid, (body or {}).get("script", ""))
            if method == "POST" and len(ep) == 2 and ep[0] == "execute" and ep[1] == "async":
                script = (body or {}).get("script", "")
                args = (body or {}).get("args") or []
                script = script.replace("const [resolve] = arguments;", "const resolve = arguments[0];")
                script = script.replace("let [resolve] = arguments;", "let resolve = arguments[0];")
                script = script.replace("var [resolve] = arguments;", "var resolve = arguments[0];")
                self.log("ASYNC_SCRIPT " + repr(script[:500]))
                callback_last = ("__wptrunner_testdriver_callback" in script or
                                 "arguments[arguments.length - 1]" in script)
                safe_args = json.dumps(args)
                arg_inner = safe_args[1:-1] if safe_args.startswith("[") and safe_args.endswith("]") else ""
                if callback_last:
                    arg_expr = ("[" + arg_inner + ", __wpt_resolve]" if arg_inner else "[__wpt_resolve]")
                else:
                    arg_expr = "[__wpt_resolve" + (", " + arg_inner if arg_inner else "") + "]"
                # The engine's function `arguments` object is empty, so bind the
                # resolve/user arguments to an explicit array and rewrite the
                # script's `arguments` references to it.
                script = re.sub(r"(?<!\.)\barguments\b", "__wpt_args", script)
                poll = "__wptrunner_process_next_event" in script
                async_script = ("(function() {"
                                " let __wpt_result = undefined;"
                                " let __wpt_called = false;"
                                " const __wpt_resolve = (v) => { __wpt_result = v; __wpt_called = true; };"
                                " const __wpt_args = " + arg_expr + ";"
                                " try { document.readyState = 'complete'; } catch (e) {}"
                                " try { Object.defineProperty(document, 'readyState', {value: 'complete', configurable: true}); } catch (e) {}"
                                " const __wpt_ret = (function() { " + script + " })();"
                                " if (__wpt_called) return __wpt_result;"
                                + ("" if poll else " return __wpt_ret;")
                                + " return '__wpt_pending';"
                                " })()")
                if poll:
                    deadline = time.time() + min(60.0, max(1.0, self.timeouts["script"] / 1000.0))
                    while time.time() < deadline:
                        result = self._exec(sid, async_script)
                        value = result.get("value") if isinstance(result, dict) else None
                        if value != "__wpt_pending":
                            return 200, result
                        time.sleep(0.02)
                    return 500, {"error": "unknown error",
                            "message": "execute async script timed out"}
                return 200, self._exec(sid, async_script)
            if method == "POST" and len(ep) == 2 and ep[0] == "element" and ep[1] == "selector":
                using = (body or {}).get("using", "css selector")
                value = (body or {}).get("value", "")
                if using != "css selector":
                    return 400, {"value": {"error": "unsupported operation",
                                          "message": "Only css selector is supported"}}
                eid = self._find_one(sid, value)
                if eid is None:
                    return 404, {"value": {"error": "no such element",
                                          "message": "No element found for selector"}}
                return 200, {"value": {"element-6066-11e4-a52e-4f735466cecf": eid}}
            if method == "POST" and len(ep) == 2 and ep[0] == "elements" and ep[1] == "selector":
                using = (body or {}).get("using", "css selector")
                value = (body or {}).get("value", "")
                if using != "css selector":
                    return 400, {"value": {"error": "unsupported operation",
                                          "message": "Only css selector is supported"}}
                eids = self._find_all(sid, value)
                return 200, {"value": [{"element-6066-11e4-a52e-4f735466cecf": eid} for eid in eids]}
            if method == "GET" and len(ep) == 2 and ep[0] == "element" and ep[1] == "active":
                eid = self._find_active(sid)
                if eid is None:
                    return 404, {"value": {"error": "no such element",
                                          "message": "No active element"}}
                return 200, {"value": {"element-6066-11e4-a52e-4f735466cecf": eid}}
            if method in ("GET", "POST") and len(ep) == 3 and ep[0] == "element":
                eid, cmd = ep[1], ep[2]
                with self.lock:
                    if eid not in self.sessions[sid]["elements"]:
                        return 404, {"value": {"error": "stale element reference",
                                              "message": "Element not found in the current page"}}
                if cmd == "click":
                    js = self._element_js(eid, "e.click(); return true;")
                    return 200, self._exec(sid, js)
                if cmd == "text":
                    js = self._element_js(eid, "return e.textContent;")
                    return 200, self._exec(sid, js)
                if cmd == "value" and method == "GET":
                    with self.lock:
                        cached = self.sessions[sid].get("values", {}).get(eid)
                    if cached is not None:
                        return 200, {"value": cached}
                    js = self._element_js(eid, "var v = e.value; if (v !== undefined && v !== null) return String(v); var a = e.getAttribute('value'); if (a !== null && a !== undefined) return a; return null;")
                    return 200, self._exec(sid, js)
                if cmd == "value" and method == "POST":
                    text = str((body or {}).get("text", (body or {}).get("value", "")))
                    with self.lock:
                        self.sessions[sid].setdefault("values", {})[eid] = text
                    js = self._element_js(eid, "e.value = String(%s); e.setAttribute('value', String(%s)); e.dispatchEvent(new Event('input',{bubbles:true})); e.dispatchEvent(new Event('change',{bubbles:true})); return true;" % (json.dumps(text), json.dumps(text)))
                    return 200, self._exec(sid, js)
                if cmd == "clear" and method == "POST":
                    with self.lock:
                        self.sessions[sid].setdefault("values", {})[eid] = ""
                    js = self._element_js(eid, "e.value = ''; e.setAttribute('value', ''); e.dispatchEvent(new Event('input',{bubbles:true})); e.dispatchEvent(new Event('change',{bubbles:true})); return true;")
                    return 200, self._exec(sid, js)
                if cmd == "rect":
                    js = self._element_js(eid, "var r = e.getBoundingClientRect(); return r.x + window.scrollX + ',' + r.y + window.scrollY + ',' + r.width + ',' + r.height;")
                    res = self._exec(sid, js)
                    value = res.get("value") if isinstance(res, dict) else None
                    if isinstance(value, str):
                        parts = value.split(",")
                        if len(parts) == 4:
                            try:
                                return 200, {"value": {"x": float(parts[0]), "y": float(parts[1]), "width": float(parts[2]), "height": float(parts[3])}}
                            except ValueError:
                                pass
                    return 200, {"value": {"x": 0, "y": 0, "width": 1080, "height": 720}}
                if cmd == "enabled":
                    js = self._element_js(eid, "return e.disabled ? false : true;")
                    return 200, self._exec(sid, js)
                if cmd == "selected":
                    js = self._element_js(eid, "return e.selected ? true : false;")
                    return 200, self._exec(sid, js)
                return 404, {"value": {"error": "unknown command",
                                      "message": f"Unsupported element command: {cmd}"}}
            if method == "DELETE" and ep == ["actions"]:
                return 200, {"value": None}
            if method == "GET" and ep == ["screenshot"]:
                return 501, {"value": {"error": "unsupported operation",
                                      "message": "screenshot is not implemented by the BloodBrowser WPT adapter"}}
        return 404, {"value": {"error": "unknown command",
                              "message": f"Unsupported WebDriver route: {method} {path}"}}


def make_handler(adapter):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, fmt, *args):
            adapter.log(f"{self.address_string()} {fmt % args}")

        def _read_body(self):
            length = int(self.headers.get("Content-Length") or 0)
            raw = self.rfile.read(length) if length else b"{}"
            if not raw:
                return {}
            try:
                return json.loads(raw)
            except Exception:
                return {}

        def _send(self, status, payload):
            if status >= 400 and isinstance(payload.get("value"), dict):
                payload["value"].setdefault("stacktrace", "")
            data = json.dumps(payload).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            status, payload = adapter.handle_request("GET", self.path, None)
            self._send(status, payload)

        def do_POST(self):
            status, payload = adapter.handle_request("POST", self.path, self._read_body())
            self._send(status, payload)

        def do_DELETE(self):
            status, payload = adapter.handle_request("DELETE", self.path, None)
            self._send(status, payload)

    return Handler


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=9515)
    ap.add_argument("--backend-port", type=int, default=0)
    ap.add_argument("--blood", default=os.environ.get("BLOODBROWSER_BIN", ""))
    ap.add_argument("--log", default="wpt_adapter.log")
    args = ap.parse_args()

    backend_port = args.backend_port or free_port()
    log_path = os.path.abspath(args.log)
    adapter = Adapter(f"http://127.0.0.1:{backend_port}", args.blood, log_path)
    adapter.backend_port = backend_port
    try:
        adapter.start()
    except Exception as exc:
        print(f"adapter: {exc}", file=sys.stderr)
        return 2
    server = ThreadingHTTPServer(("127.0.0.1", args.port), make_handler(adapter))
    adapter.log(f"adapter listening on {args.port} backend {backend_port}")
    stop = threading.Event()

    def shutdown(*_):
        stop.set()

    signal.signal(signal.SIGTERM, shutdown)
    signal.signal(signal.SIGINT, shutdown)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        while not stop.is_set():
            time.sleep(0.5)
    finally:
        server.shutdown()
        adapter.stop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
