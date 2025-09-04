#include <cxxopts.hpp>
#include <iostream>
#include <thread>
#include <atomic>
#include <vector>
#include <cstring>
#include <cctype>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <mutex>

using namespace std;

mutex cout_mtx;

speed_t get_baud(int baud) {
    switch (baud) {
        case 9600: return B9600;
        case 19200: return B19200;
        case 38400: return B38400;
        case 57600: return B57600;
        case 115200: return B115200;
        default:
            cerr << "Unsupported baudrate " << baud << ", using 9600.\n";
            return B9600;
    }
}

int open_port(const char* name, int baudrate) {
    int fd = open(name, O_RDWR | O_NOCTTY);
    if (fd < 0) { perror(name); return -1; }

    struct termios tty;
    if (tcgetattr(fd, &tty) != 0) { perror("tcgetattr"); close(fd); return -1; }

    cfsetispeed(&tty, get_baud(baudrate));
    cfsetospeed(&tty, get_baud(baudrate));

    tty.c_cflag &= ~PARENB;
    tty.c_cflag &= ~CSTOPB;
    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8;
    tty.c_cflag &= ~CRTSCTS;
    tty.c_cflag |= CREAD | CLOCAL;

    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_oflag &= ~OPOST;

    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 1;

    if (tcsetattr(fd, TCSANOW, &tty) != 0) { perror("tcsetattr"); close(fd); return -1; }
    
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) { perror("fcntl F_GETFL"); close(fd); return -1; }
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) { perror("fcntl F_SETFL"); close(fd); return -1; }


    return fd;
}


string bytes_to_string(const uint8_t* data, int n) {
    string s;
    for (int i = 0; i < n; i++) {
        if (isprint(data[i])) s.push_back(static_cast<char>(data[i]));
        else {
            char buf[5];
            snprintf(buf, sizeof(buf), "\\x%02X", data[i]);
            s.append(buf);
        }
    }
    return s;
}

void forward_data(int src_fd, const char* src_name, int dst_fd, atomic<bool>& running) {
    uint8_t buf[2048];

    while (running.load()) {
        int n = read(src_fd, buf, sizeof(buf));
        if (n > 0) {
            string msg = bytes_to_string(buf, n);
            {
                lock_guard<mutex> lock(cout_mtx);
                cout << "[" << src_name << "] " << msg << "\n";
            }

            int written = 0;
            while (written < n) {
                int w = write(dst_fd, buf + written, n - written);
                if (w > 0) written += w;
                else if (w < 0 && errno != EAGAIN && errno != EINTR) {
                    perror("write");
                    break;
                }
            }
        } else if (n < 0 && errno != EAGAIN) {
            perror(src_name);
            break;
        }

        this_thread::sleep_for(chrono::milliseconds(10));
    }
}

int main(int argc, char* argv[]) {
    cxxopts::Options options("wirecat", "Serial port bridge");

    options.add_options()
    ("a", "Port A", cxxopts::value<string>())
    ("b", "Port B", cxxopts::value<string>())
    ("r", "Baudrate", cxxopts::value<int>());

    auto result = options.parse(argc, argv);

    if (!result.count("a") || !result.count("b") || !result.count("r")) {
        cerr << "Usage: wirecat -a <portA> -b <portB> -r <baudrate>\n";
        return 1;
    }

    string dev1 = result["a"].as<string>();
    string dev2 = result["b"].as<string>();
    int baudrate = result["r"].as<int>();

    int fd1 = open_port(dev1.c_str(), baudrate);
    int fd2 = open_port(dev2.c_str(), baudrate);

    if (fd1 < 0 || fd2 < 0) return 1;

    atomic<bool> running(true);

    thread t1(forward_data, fd1, dev1.c_str(), fd2, ref(running));
    thread t2(forward_data, fd2, dev2.c_str(), fd1, ref(running));

    cout << "Bridge running, press Enter to quit...\n";
    cin.get();

    running.store(false);

    t1.join();
    t2.join();

    close(fd1);
    close(fd2);

    return 0;
}
