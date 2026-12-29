export module paniterm.ssh.metrics;

import std;

namespace paniterm::ssh {

// 固定的只读命令。每次采样只开一个 exec 通道，避免占用交互式 PTY。
// /proc/stat 的 guest 时间已包含在 user/nice 中，网络汇总不含回环接口。
export std::string RemoteMetricsCommand() {
    return R"(export LC_ALL=C
test -r /proc/stat || exit 1
awk '
$1 == "cpu" { print "CPU", $2, $3, $4, $5, $6, $7, $8, $9 }
$1 == "MemTotal:" { total=$2 }
$1 == "MemAvailable:" { avail=$2 }
FILENAME == "/proc/uptime" { up=$1 }
FILENAME == "/proc/net/dev" && $1 ~ /:$/ && $1 != "lo:" && NF >= 17 {
    rx+=$2; tx+=$10; net=1
}
END {
    if (total && avail != "") print "MEM", total, avail
    if (up && net) printf "NET %s %.0f %.0f\n", up, rx, tx
}' /proc/stat /proc/meminfo /proc/uptime /proc/net/dev
df -kP / | awk 'NR==2 { print "ROOT", $2, $3 }')";
}

export struct MetricCapacity {
    double total_kib = 0;
    double used_kib = 0;
};

export struct RemoteSample {
    struct Cpu { double total, idle; };
    struct Network { double seconds, received, sent; };
    std::optional<Cpu> cpu;
    std::optional<Network> net;
    std::optional<MetricCapacity> memory;
    std::optional<MetricCapacity> disk;
};

// 独立校验每行，允许登录横幅、部分文件缺失或受限的 df。
export std::optional<RemoteSample> ParseRemoteSample(const std::string& output) {
    RemoteSample result;
    std::istringstream lines(output);
    for (std::string line; std::getline(lines, line);) {
        std::istringstream fields(line);
        fields.imbue(std::locale::classic());
        std::string key;
        fields >> key;
        auto read = [&fields](auto&... values) {
            std::string extra;
            return (fields >> ... >> values) && !(fields >> extra) &&
                   ((values >= 0 && values <= static_cast<double>(std::numeric_limits<std::uint64_t>::max())) && ...);
        };
        if (key == "CPU") {
            double user, nice, system, idle, wait, irq, soft, steal;
            if (read(user, nice, system, idle, wait, irq, soft, steal)) {
                result.cpu = {user + nice + system + idle + wait + irq + soft + steal, idle + wait};
            }
        } else if (key == "NET") {
            double seconds, rx, tx;
            if (read(seconds, rx, tx) && seconds > 0) result.net = {seconds, rx, tx};
        } else if (key == "MEM" || key == "ROOT") {
            double total, value;
            if (!read(total, value) || total <= 0 || value > total) continue;
            if (key == "MEM") result.memory = {total, total - value};
            else result.disk = {total, value};
        }
    }
    if (!result.cpu && !result.memory && !result.disk && !result.net) return std::nullopt;
    return result;
}

export struct RemoteRates {
    std::optional<double> cpu_fraction;
    std::optional<double> rx_per_second;
    std::optional<double> tx_per_second;
};

// 使用远端开机时钟，避免网络往返耗时影响速率。计数器回退后等待下一对样本。
export RemoteRates CalculateRemoteRates(const RemoteSample& before, const RemoteSample& now) {
    RemoteRates rates;
    if (before.cpu && now.cpu) {
        const double total = now.cpu->total - before.cpu->total;
        const double idle = now.cpu->idle - before.cpu->idle;
        if (total > 0 && idle >= 0 && idle <= total) rates.cpu_fraction = 1.0 - idle / total;
    }
    if (before.net && now.net) {
        const double elapsed = now.net->seconds - before.net->seconds;
        if (elapsed >= 0.01 && now.net->received >= before.net->received && now.net->sent >= before.net->sent) {
            rates.rx_per_second = (now.net->received - before.net->received) / elapsed;
            rates.tx_per_second = (now.net->sent - before.net->sent) / elapsed;
        }
    }
    return rates;
}

} // namespace paniterm::ssh
