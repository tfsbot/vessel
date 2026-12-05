// Runs TouchServer with a fake layout so the touch page and protocol can be tested without Rack.
#include "../vcv-receiver/src/TouchServer.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <thread>
#include <chrono>
#include <atomic>
#include <cmath>
int main(int argc, char** argv) {
    std::ifstream f(argc > 1 ? argv[1] : "vcv-receiver/res/touch.html");
    std::stringstream ss; ss << f.rdbuf();
    touch::TouchServer s;
    float vals[8] = {0.2f, 0.5f, 0, 1, 0.3f, 0.7f, 0.5f, 0.5f};
    s.onSet = [&](int h, float v) { printf("SET %d %.3f\n", h, v); fflush(stdout); if (h >= 0 && h < 8) vals[h] = v; };
    printf("accept(dGhlIHNhbXBsZSBub25jZQ==) = %s\n", touch::TouchServer::websocketAccept("dGhlIHNhbXBsZSBub25jZQ==").c_str());
    s.start(9080, ss.str());
    const char* layout = R"({"t":"layout","cols":8,"rows":5,"pages":["Main","FX"],"controls":[
      {"i":0,"type":"fader","page":0,"x":0,"y":0,"w":1,"h":5,"label":"Cutoff","color":"#e8743b","maps":[{"h":0,"name":"VCF › Freq"}]},
      {"i":1,"type":"fader","page":0,"x":1,"y":0,"w":1,"h":5,"label":"Reso","color":"#19a979","maps":[{"h":1,"name":"VCF › Res"}]},
      {"i":2,"type":"button","page":0,"x":2,"y":3,"w":2,"h":2,"label":"Trig","color":"#ed4a7b","maps":[{"h":2,"name":"Seq › Run"}]},
      {"i":3,"type":"toggle","page":0,"x":4,"y":3,"w":2,"h":2,"label":"Run","color":"#945ecf","maps":[{"h":3,"name":"Clock › Run"}]},
      {"i":4,"type":"knob","page":0,"x":2,"y":0,"w":2,"h":3,"label":"Decay","color":"#13a4b4","maps":[{"h":4,"name":"ADSR › Decay"}]},
      {"i":5,"type":"xy","page":0,"x":4,"y":0,"w":4,"h":3,"label":"Morph","color":"#525df4","maps":[{"h":6,"name":"Osc › Wave"},{"h":7,"name":"Osc › Fold"}]},
      {"i":6,"type":"knob","page":0,"x":6,"y":3,"w":2,"h":2,"label":"Free","color":"#bf399e","maps":[{"h":-1,"name":""}]},
      {"i":7,"type":"fader","page":1,"x":0,"y":0,"w":4,"h":1,"label":"Delay mix","color":"#e8743b","maps":[{"h":5,"name":"Delay › Mix"}]}
    ]})";
    s.setLayout(layout);
    std::atomic<bool> run{true};
    int secs = argc > 2 ? atoi(argv[2]) : 30;
    auto t0 = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(secs)) {
        char buf[1024]; std::string v = R"({"t":"values","v":[)";
        for (int h = 0; h < 8; ++h) { snprintf(buf, sizeof buf, "%s[%d,%.4f,\"%.0f%%\"]", h ? "," : "", h, vals[h], vals[h] * 100); v += buf; }
        v += "]}";
        s.setValues(v);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    printf("clients at end: %d listenFailed=%d\n", s.clientCount.load(), (int)s.listenFailed);
    s.stop();
}
