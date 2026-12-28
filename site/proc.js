// The files of a device that does not exist, for the examples that read /proc and /sys:
// in the file system of the engine, new numbers every second.
//
//   fakeDevice(module.FS)
function fakeDevice(fs) {
    "use strict";
    const MEMORY = 948304;          // kB
    const PROCESSES = [             // pid, name, command, kB, threads
        [1, "systemd", "/sbin/init", 9120, 1],
        [148, "systemd-journal", "/usr/lib/systemd/systemd-journald", 14200, 1],
        [176, "systemd-udevd", "/usr/lib/systemd/systemd-udevd", 7040, 1],
        [312, "avahi-daemon", "avahi-daemon: running [device.local]", 3480, 1],
        [315, "dbus-daemon", "/usr/bin/dbus-daemon --system", 4210, 1],
        [341, "wpa_supplicant", "/usr/sbin/wpa_supplicant -u -s", 8020, 1],
        [402, "chronyd", "/usr/sbin/chronyd -F 1", 2960, 1],
        [455, "sshd", "sshd: /usr/sbin/sshd -D", 6890, 1],
        [498, "agetty", "/sbin/agetty -o -- \\u --noreset ttyS0", 1980, 1],
        [611, "qorejs", "qorejs --serve-web dashboard.qml 0.0.0.0:80", 58300, 3],
        [640, "mosquitto", "/usr/sbin/mosquitto -c /etc/mosquitto.conf", 7650, 1],
        [702, "logger.js", "qorejs /opt/app/logger.js", 41200, 2]
    ];
    // What comes and goes: one of these at a time, each with a new pid.
    const SHORT = [["logrotate", "/usr/sbin/logrotate /etc/logrotate.conf", 2100], ["fstrim", "/sbin/fstrim /data", 1700],
                   ["curl", "curl -s https://time.example/", 5200]];
    let pid = 702, seconds = 0, passing = null;
    const start = Date.now() - 3 * 86400e3 - 5 * 3600e3;
    let load = [0.6, 0.5, 0.4], used = 312000, degrees = 51;
    const INTERFACES = [["lo", 48210, 512], ["eth0", 91204880, 104220], ["wlan0", 7310220, 21904]];    // bytes, packets

    function write(path, text) {
        fs.mkdirTree(path.replace(/\/[^/]*$/, ""));
        fs.writeFile(path, text);
    }
    function about(value, step, low, high) {
        return Math.min(high, Math.max(low, value + (Math.random() * 2 - 1) * step));
    }
    function tick() {
        const now = about(load[0], 0.25, 0.1, 2.6);
        load = [now, load[1] + (now - load[1]) / 60, load[2] + (now - load[2]) / 180];
        used = about(used, 6000, 260000, 520000);
        degrees = about(degrees, 0.6, 46, 63);
        write("/proc/loadavg", load.map((l) => l.toFixed(2)).join(" ") + " 1/" + PROCESSES.length + " 702\n");
        write("/proc/uptime", ((Date.now() - start) / 1000).toFixed(2) + " 0.00\n");
        write("/proc/meminfo", "MemTotal: " + MEMORY + " kB\nMemFree: 201000 kB\nMemAvailable: " +
              Math.round(MEMORY - used) + " kB\n");
        write("/proc/net/dev", "Inter-|   Receive  |  Transmit\n face |bytes packets errs drop fifo frame compressed multicast|bytes packets errs drop fifo colls carrier compressed\n" +
              INTERFACES.map((it) => {
                  const packets = it[0] === "lo" ? 0 : Math.floor(Math.random() * 12);
                  it[1] += packets * 340;
                  it[2] += packets;
                  return it[0].padStart(6) + ": " + it[1] + " " + it[2] + " 0 0 0 0 0 0 " + (it[1] >> 2) + " " + (it[2] >> 1) + " 0 0 0 0 0 0\n";
              }).join(""));
        write("/sys/class/thermal/thermal_zone0/temp", Math.round(degrees * 1000) + "\n");
        if (++seconds % 3 === 0) {
            if (passing) {
                ["status", "cmdline"].forEach((file) => fs.unlink("/proc/" + passing[0] + "/" + file));
                fs.rmdir("/proc/" + passing[0]);
                passing = null;
            } else {
                pid += 1 + Math.floor(Math.random() * 20);
                passing = [pid, ...SHORT[seconds / 6 % SHORT.length | 0], 1];
            }
        }
        PROCESSES.concat(passing ? [passing] : []).forEach(([pid, name, command, kb, threads]) => {
            write("/proc/" + pid + "/status",
                  "Name:\t" + name + "\nState:\tS (sleeping)\nPPid:\t" + (pid === 1 ? 0 : 1) +
                  "\nVmRSS:\t" + Math.round(kb * about(1, 0.02, 0.9, 1.1)) + " kB\nThreads:\t" + threads + "\n");
            write("/proc/" + pid + "/cmdline", command.replace(/ /g, "\0") + "\0");
        });
    }
    write("/proc/mounts", "/dev/root / ext4 ro,relatime 0 0\nproc /proc proc rw,relatime 0 0\nsysfs /sys sysfs rw,relatime 0 0\n" +
          "tmpfs /tmp tmpfs rw,nosuid,nodev 0 0\n/dev/mmcblk0p3 /data ext4 rw,noatime 0 0\n");
    write("/proc/cpuinfo", [0, 1, 2, 3].map((n) => "processor\t: " + n + "\n").join("\n"));
    tick();
    setInterval(tick, 1000);
}
