local ffi = require("ffi")

local function fi(x)
    return string.format("%d", tonumber(x))
end

local function ff(x)
    return string.format("%.17g", tonumber(x))
end

ffi.cdef[[
typedef struct { long tv_sec; long tv_nsec; } TmfTimespec;
struct TmfPollfd { int fd; short events; short revents; };
struct TmfMinistat { unsigned long st_dev; unsigned long st_ino;
                     unsigned long st_nlink; unsigned int st_mode; };
int getpid(void);
unsigned long strlen(const char *s);
int snprintf(char *buf, unsigned long n, const char *fmt, ...);
int open(const char *path, int flags, ...);
int read(int fd, void *buf, unsigned long n);
int write(int fd, const void *buf, unsigned long n);
int close(int fd);
int pipe(int fds[2]);
int poll(struct TmfPollfd *fds, unsigned long nfds, int timeout);
int clock_gettime(int clk, TmfTimespec *tp);
int stat(const char *path, void *buf);
char *strerror(int errnum);
void free(void *p);
]]

local C = ffi.C
print("getpid positive", C.getpid() > 0)
print("getpid stable", C.getpid() == C.getpid())
print("strlen", fi(C.strlen("hello")), fi(C.strlen("")))
print("strlen uint8 array", fi(C.strlen(ffi.new("uint8_t[4]", 65, 66))))

local buf = ffi.new("char[64]")
local n = C.snprintf(buf, ffi.sizeof(buf), "%s=%.2f", "pi", 3.5)
print("snprintf", fi(n), ffi.string(buf))
n = C.snprintf(buf, ffi.sizeof(buf), "%s", "plain")
print("snprintf plain", fi(n), ffi.string(buf))

local path = "/tmp/tmf-libc-test.txt"
local fd = C.open(path, 577, 420)
print("open for write positive", fd >= 0)
print("write", fi(C.write(fd, "hello", 5)))
print("close after write", fi(C.close(fd)))
fd = C.open(path, 0)
print("open for read positive", fd >= 0)
local data = ffi.new("char[16]")
print("read", fi(C.read(fd, data, 5)), ffi.string(data, 5))
print("close after read", fi(C.close(fd)))

local fds = ffi.new("int[2]")
print("pipe", fi(C.pipe(fds)))
print("pipe write", fi(C.write(fds[1], "x", 1)))
local pfd = ffi.new("struct TmfPollfd[1]")
pfd[0].fd = fds[0]
pfd[0].events = 1
print("poll", fi(C.poll(pfd, 1, 0)), fi(pfd[0].revents))
local byte = ffi.new("char[1]")
print("pipe read", fi(C.read(fds[0], byte, 1)), ffi.string(byte, 1))
print("close pipe read", fi(C.close(fds[0])))
print("close pipe write", fi(C.close(fds[1])))

local ts = ffi.new("TmfTimespec")
print("clock_gettime", fi(C.clock_gettime(1, ts)))
print("clock positive", ts.tv_sec > 0, ts.tv_nsec >= 0,
      ts.tv_nsec < 1000000000)

local stbuf = ffi.new("char[256]")
print("stat file", fi(C.stat(path, stbuf)))
local st = ffi.cast("struct TmfMinistat *", stbuf)
print("stat is regular", math.floor(st.st_mode / 4096) % 16 == 8)
ffi.errno(0)
print("stat missing", fi(C.stat("/tmp/tmf-libc-no-such-file", stbuf)))
print("errno after stat", fi(ffi.errno()))
print("strerror 2", ffi.string(C.strerror(2)))

ffi.errno(0)
print("open missing", fi(C.open("/tmp/tmf-libc-no-such-file", 0)))
print("errno after open", fi(ffi.errno()))
print("error text", ffi.string(C.strerror(ffi.errno())))
ffi.cdef[[double sin(double);]]
local lc = ffi.load("c")
print("load c getpid positive", lc.getpid() > 0)
local lm = ffi.load("m")
print("load m sin zero", fi(lm.sin(0)))
local fv = C.free(nil)
print("free nil result is nil", fv == nil)

print("end of libc")
