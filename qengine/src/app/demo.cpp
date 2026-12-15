// demo.cpp - command-line demonstration of QEngine.
//   build/demo [--backend fenwick] [--policy FAIR] [--echo]   (commands on stdin; "help" lists them)
#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>
#include "engine.h"

using namespace qe;

static int64_t clockNow = 9 * 3600;  // simulated clock in seconds, starts at 09:00

static std::string clockText() {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02lld:%02lld", (long long)(clockNow / 3600 % 24), (long long)(clockNow / 60 % 60));
    return buf;
}

static std::string ordinal(long long n) {
    const char* suf = "th";
    if (n % 100 < 11 || n % 100 > 13) {
        if (n % 10 == 1) suf = "st";
        else if (n % 10 == 2) suf = "nd";
        else if (n % 10 == 3) suf = "rd";
    }
    return std::to_string(n) + suf;
}

static void printUpdates(QueueEngine& q) {
    for (const PositionUpdate& u : q.drainUpdates()) {
        if (u.status == TokenStatus::Waiting && u.from > 0)
            std::printf("    [watch] token %llu moved from %s to %s\n", (unsigned long long)u.token,
                        ordinal(u.from).c_str(), ordinal(u.to).c_str());
        else
            std::printf("    [watch] token %llu is now %s\n", (unsigned long long)u.token, statusName(u.status));
    }
}

static void describeToken(QueueEngine& q, uint64_t token) {
    TokenStatus st = q.status(token);
    if (st != TokenStatus::Waiting) {
        std::printf("  token %llu: %s\n", (unsigned long long)token, statusName(st));
        return;
    }
    long long pos = q.position(token);
    std::printf("  token %llu: position %lld, about %s", (unsigned long long)token, pos, formatDuration(q.eta(token)).c_str());
    double worst = q.worstCaseEta(token);
    if (q.policy() == Policy::FAIR) std::printf(", at most %s", formatDuration(worst).c_str());
    std::printf("\n");
}

static void help() {
    std::puts("commands:\n"
              "  join <user> [priority 0-3]   join the current queue\n"
              "  serve                        serve the next person\n"
              "  cancel <token>               leave the queue\n"
              "  pos <token>                  position and waiting-time estimate\n"
              "  watch <token>                report every change of this token's position\n"
              "  show                         everyone waiting, in serving order\n"
              "  stats                        statistics for staff\n"
              "  wait <minutes>               move the clock forward\n"
              "  queue <name> [backend] [policy]   open another queue\n"
              "  use <name>                   switch to another queue\n"
              "  recommend                    the queue where a newcomer waits least\n"
              "  quit");
}

int main(int argc, char** argv) {
    EngineConfig cfg;
    cfg.name = "main";
    bool echo = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--backend" && i + 1 < argc) cfg.backend = argv[++i];
        else if (a == "--policy" && i + 1 < argc) {
            if (!parsePolicy(argv[++i], cfg.backendConfig.policy)) { std::fprintf(stderr, "bad policy\n"); return 2; }
        } else if (a == "--echo") echo = true;
        else { std::fprintf(stderr, "usage: demo [--backend NAME] [--policy FIFO|STRICT|FAIR] [--echo]\n"); return 2; }
    }
    QueueManager mgr;
    QueueEngine* q;
    try {
        q = &mgr.add(cfg);
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "%s\n", ex.what());
        return 2;
    }
    std::printf("QEngine demo: queue '%s', backend %s, policy %s. Type 'help'.\n", q->name().c_str(),
                q->backendName().c_str(), policyName(q->policy()));

    std::string line;
    while (true) {
        if (!echo) std::printf("%s> ", clockText().c_str());
        if (!std::getline(std::cin, line)) break;
        if (line.empty() || line[0] == '#') {
            if (echo && !line.empty()) std::printf("%s\n", line.c_str());
            continue;
        }
        if (echo) std::printf("%s [%s] > %s\n", clockText().c_str(), q->name().c_str(), line.c_str());
        std::istringstream in(line);
        std::string cmd;
        in >> cmd;
        if (cmd == "quit" || cmd == "exit") break;
        else if (cmd == "help") help();
        else if (cmd == "join") {
            unsigned long long user = 0;
            int prio = 0;
            if (!(in >> user)) { std::puts("  usage: join <user> [priority]"); continue; }
            in >> prio;
            JoinResult r = q->join(user, prio, clockNow);
            if (!r.ok) std::printf("  refused: %s\n", r.error.c_str());
            else {
                std::printf("  user %llu%s got token %llu\n", user, prio ? (" (priority " + std::to_string(prio) + ")").c_str() : "",
                            (unsigned long long)r.token);
                describeToken(*q, r.token);
            }
        } else if (cmd == "serve") {
            Entry e;
            if (!q->serve(clockNow, &e)) std::puts("  nobody is waiting");
            else std::printf("  serving token %llu (user %llu, priority %d) after waiting %s\n", (unsigned long long)e.seq,
                             (unsigned long long)e.userId, e.priority, formatDuration(double(clockNow - e.joinTime)).c_str());
        } else if (cmd == "cancel") {
            unsigned long long t = 0;
            in >> t;
            std::printf(q->cancel(t, clockNow) ? "  token %llu cancelled\n" : "  token %llu is not waiting\n", t);
        } else if (cmd == "pos") {
            unsigned long long t = 0;
            in >> t;
            describeToken(*q, t);
        } else if (cmd == "watch") {
            unsigned long long t = 0;
            in >> t;
            q->watch(t);
            std::printf("  watching token %llu\n", t);
        } else if (cmd == "show") {
            std::vector<Entry> all = q->waitingInOrder();
            std::printf("  %zu waiting:", all.size());
            for (const Entry& e : all) std::printf(" %llu%s", (unsigned long long)e.seq, e.priority ? ("(p" + std::to_string(e.priority) + ")").c_str() : "");
            std::printf("\n");
        } else if (cmd == "stats") {
            EngineStats s = q->stats();
            std::printf("  joined %llu, served %llu, cancelled %llu, refused %llu, abandonment %.0f%%\n",
                        (unsigned long long)s.joined, (unsigned long long)s.served, (unsigned long long)s.cancelled,
                        (unsigned long long)s.refused, s.abandonmentRate * 100);
            std::printf("  average wait %s, longest wait %s, average service time %s\n", formatDuration(s.averageWait).c_str(),
                        formatDuration(double(s.longestWait)).c_str(), formatDuration(s.averageServiceTime).c_str());
            std::printf("  waiting now %zu, peak %zu\n", s.waiting, s.peakSize);
        } else if (cmd == "wait") {
            double m = 0;
            in >> m;
            clockNow += static_cast<int64_t>(m * 60);
            std::printf("  clock is now %s\n", clockText().c_str());
        } else if (cmd == "queue") {
            EngineConfig c2 = cfg;
            in >> c2.name;
            std::string b, p;
            if (in >> b) c2.backend = b;
            if (in >> p && !parsePolicy(p.c_str(), c2.backendConfig.policy)) { std::puts("  bad policy"); continue; }
            if (c2.name.empty() || mgr.get(c2.name)) { std::puts("  need a new queue name"); continue; }
            try {
                q = &mgr.add(c2);
                std::printf("  opened queue '%s' (%s, %s) and switched to it\n", q->name().c_str(), q->backendName().c_str(),
                            policyName(q->policy()));
            } catch (const std::exception& ex) {
                std::printf("  %s\n", ex.what());
            }
        } else if (cmd == "use") {
            std::string n;
            in >> n;
            QueueEngine* other = mgr.get(n);
            if (!other) std::printf("  no queue named '%s'\n", n.c_str());
            else q = other;
        } else if (cmd == "recommend") {
            for (size_t i = 0; i < mgr.count(); ++i)
                std::printf("  %-10s %zu waiting, a newcomer would wait about %s\n", mgr.at(i).name().c_str(), mgr.at(i).size(),
                            formatDuration(mgr.at(i).etaForNewArrival()).c_str());
            std::printf("  recommended: %s\n", mgr.recommend()->name().c_str());
        } else {
            std::printf("  unknown command '%s' (try help)\n", cmd.c_str());
        }
        printUpdates(*q);
    }
    return 0;
}
