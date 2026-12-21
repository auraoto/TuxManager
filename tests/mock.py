"""Local-only fixture. No traffic goes to an AI provider."""

import os, http.server, json, subprocess, threading


class Chat(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        data = json.loads(self.rfile.read(int(self.headers["content-length"])))
        assert self.path == "/v1/chat/completions"
        assert self.headers["Authorization"] == "Bearer fixture-key"
        assert data["model"] == "test-model"
        assert "Ubuntu" in data["messages"][0]["content"]
        assert "GNOME" in data["messages"][0]["content"]
        ctx = json.loads(data["messages"][-1]["content"])
        if ctx["question"] == "partition kernel":
            assert "Answer in English" in data["messages"][0]["content"]
            assert "Select Try or Install" in data["messages"][0]["content"]
        else:
            assert len(ctx["reference_material"]) == 2
        reply = json.dumps(
            {"choices": [{"message": {"content": "fixture answer"}}]}
        ).encode()
        self.send_response(200)
        self.send_header("Content-Length", str(len(reply)))
        self.end_headers()
        self.wfile.write(reply)


with http.server.HTTPServer(("127.0.0.1", 0), Chat) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    os.environ["TUX_TEST_PORT"] = str(server.server_port)
    result = subprocess.call(["build/test.exe"])
    server.shutdown()
    raise SystemExit(result)
