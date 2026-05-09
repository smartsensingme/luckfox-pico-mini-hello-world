![SmartSensing.me Logo](https://smartsensing.me/ssme-logo.png)
# Deterministic Loop on a LuckFox Pico Mini B Board

[Ler em Português](README.PT-BR.md)

**Problem:** Unlike bare-metal development or an RTOS focused on the microcontroller (such as found in the ESP32 family or an STM32 dealing with DSP), the Linux scheduler on the RV1103's Cortex-A7 core is designed to be fair with multiple processes, which generates unacceptable jitter (latency variation) for control loops or high-frequency data acquisition systems.

**Solution:** The best alternative in the Linux ecosystem is to escape from "user-space" (where normal applications run) and go into "kernel-space".

- **How it works:** The control loop is written in C as a **Kernel Module (.ko)**. The execution of the loop is tied directly to a hardware interrupt (an SoC hardware timer).

- **Pros:** When the interrupt triggers, the kernel pauses whatever it's doing and executes your routine. The determinism is very good (latency in the tens of microseconds).

- **Cons:** Any pointer error or infinite loop in the code causes a Kernel Panic, crashing the entire board. Developing and debugging requires more care.

In this document, we discuss in detail:

- How to prepare the LuckFox SDK to compile the Kernel module and the user-space program.

- A practical example of how to make the control loop in kernel-space.

- How to exchange data between the control loop and tasks running in user-space.

- An efficient logging system to help debug systems using the architecture proposed in this document.

## 1. Preparing the LuckFox SDK

### 1.1 Install Dependencies

Rockchip's build system requires some standard packages for cross-compilation and device tree manipulation. Open the terminal and install the necessary tools:

```bash
sudo apt update
sudo apt install -y git build-essential cmake libncurses5-dev libssl-dev \
                    bison flex gcc-arm-linux-gnueabihf u-boot-tools \
                    device-tree-compiler mtd-utils liblz4-tool \
                    libudev-dev libusb-1.0-0-dev dh-autoreconf \
                    pkg-config libusb-1.0-0 build-essential \
                    python-is-python3 adb
```

### 1.2. Clone the Repository

LuckFox maintains the official code on GitHub. Create or navigate to a directory where you usually organize your projects and clone it. The repository is a bit heavy, so it might take a few minutes:

```bash
git clone https://github.com/LuckfoxTECH/luckfox-pico.git
cd luckfox-pico
```

*Tip:* It is not necessary to use `--recurse-submodules` during the initial cloning. Internal build scripts will download additional tools if necessary.

### 1.3. Configure the Target Board (Lunch)

The Linux Kernel is extremely paranoid. When you compile a module, the system inserts an invisible string into it called **Vermagic** (Version Magic). This string contains the exact kernel version, the architecture, and even the source code commit hash.

- **When you buy a new board:** It is running the factory firmware (flashed in China months ago).

- **On your current computer:** You will compile the module using the SDK you just cloned from GitHub (which has updates, patches, and a different hash).

When `insmod` tries to inject the module you create into your new board, the board's Kernel reads the Vermagic. If the versions don't match 100% exactly, it aborts the operation to avoid a Kernel Panic.

Therefore, simply compiling your Kernel module code is not enough. **It is necessary to compile the entire system that runs on the LuckFox Pico Mini so that it is 100% compatible with the Kernel module you compile on your machine.**

#### The Definitive Solution

Below is a step-by-step guide on how to do this in Zorin OS Linux.

## 2. Updating the LuckFox Pico Mini Linux System

We need to compile the complete system image in your SDK and flash it to the LuckFox memory. Follow the steps below.

### 2.1. Compile the Complete Image

We need the SDK to build the entire system (U-Boot, Kernel, RootFS) for the LuckFox board.

Open the terminal at the root of your SDK and execute:

```bash
./build.sh lunch
```

An interactive menu will appear in the terminal. You need to select the option corresponding to the **LuckFox Pico Mini**. You will see options like `luckfox_pico_mini_a` (no native flash storage, boot from SD) or `luckfox_pico_mini_b` (with SPI NAND memory). Type the number corresponding to your version and press Enter.

*Warning: This process will compile the entire operating system. It may take 10 to 30 minutes depending on your processor.*

When finished, the final operating system files will be gathered in the `output/image` folder.

### 2.2. Put the Board in MaskRom Mode

To overwrite the SPI NAND memory of the Pico Mini B, you need to put it into flash mode:

1. Disconnect the USB cable from the board.

2. Press and **hold** the small physical button labeled **BOOT** on the board.

3. Connect the USB cable to the computer.

4. Release the BOOT button right after.

To confirm if your Zorin OS detected the board in flash mode, run:

```bash
lsusb | grep Rockchip
```

*(You should see a device listed, indicating it is ready to receive the new firmware).*

### 2.3. Flashing the Generated Image to the Board

We will use `upgrade_tool`. This is Rockchip's official, proprietary tool, provided as a ready-to-use binary for Linux. It is complete and handles the whole cycle: recognizes the board in MaskRom mode, formats the memory, sends the temporary bootloader, and flashes the complete image (`update.img`) or individual partitions. Running on your Zorin OS, this is by far the most direct and "plug and play" option.

First, let's locate the tool inside the `tools/` folder and ensure it has execution permission:

```bash
UPGRADE_TOOL=$(find tools/linux/ -name "upgrade_tool" | head -n 1)
chmod +x $UPGRADE_TOOL
```

Now, execute the Upgrade Firmware command (`uf`):

```bash
sudo $UPGRADE_TOOL uf output/image/update.img
```

You will see the flashing progress in the terminal. When it reaches 100% and confirms success, simply reboot the board:

```bash
sudo $UPGRADE_TOOL rd
```

From this moment on, the board will boot with your updated system, and the new board kernel will accept the module you compile on your machine.

## 3. How to Access the Linux System Flashed on the LuckFox

On the LuckFox Pico (and many minimalist embedded systems generated by Buildroot), the SSH server (usually Dropbear) may not start automatically from the factory. Instead, Rockchip and LuckFox use **ADB (Android Debug Bridge)** as the main USB communication tool. In this case, to access the Linux terminal on the LuckFox board, we must do the following.

1. Install ADB on your Linux (if you haven't already):
   
   ```bash
   sudo apt update
   sudo apt install adb
   ```

2. Check if the board was recognized by ADB:

```bash
   adb devices
```

*(If a device is listed, great. If the list is empty, force the connection by IP by running: `adb connect 172.32.0.93`).*

3. Enter the board's terminal:

```
   adb shell
```

Boom! You should be inside the LuckFox terminal (with root user) without needing a password.

## 4. Your Application Running as a System Daemon

In a real product, you don't have a keyboard and monitor plugged into the board to run a `./app`. The system needs to power on, load the module into the kernel, and automatically start the application in the background, or allow you to control it via the network.

In Zorin OS (and Ubuntu), you are used to `systemd` (commands like `systemctl start my_app`). But the LuckFox Pico, being a minimalist embedded system made with Buildroot, uses the classic **SysVinit** with the BusyBox **`start-stop-daemon`** utility.

To turn your project into a professional Daemon (service), we need to replace `printf` with system logs.

Since the application will run "invisibly" in the background, it won't have a terminal to print the `printf` statements. If you leave the `printf` calls, the data goes into limbo. We need to teach the app to use the central Linux log (**Syslog**).

This is done using lines of code like the following.

```c
syslog(LOG_INFO, "Daemon running and waiting for Kernel signals.");
```

 This function sends the message to an operating system process called `syslogd` (System Logging Daemon), which takes the text and writes it to the physical file `/var/log/messages`.

## 5. Your Control Loop Running as a Kernel Module

The Kernel cannot use `syslog()` because it does not have access to User-Space libraries. When your `hello_dev.c` calls `printk()`, the message does not go to a file on disk. It goes to the **Kernel Ring Buffer**.

- **What is the Ring Buffer?** It is a tiny, circular piece of RAM. It is super fast and shielded. If it fills up, the oldest messages are erased to make room for new ones. It is what you read when you type the `dmesg` command in the terminal.

To send messages to the Kernel Ring Buffer, we use the following instruction.

```c
printk(KERN_INFO "[hello_dev] [Kernel] Asynchronous module loaded.\n");
```

### 5.1. The Meeting Point (The klogd Bridge)

If the Kernel throws the message into RAM and Syslog throws it into the file, how did the Kernel messages end up in the `/var/log/messages` file?

There is a small "bridge" process in Linux called **`klogd`** (Kernel Log Daemon) — or, in the case of your LuckFox's BusyBox, `syslogd` itself plays this dual role by reading the special file `/proc/kmsg`.

The job of this bridge is simple:

1. It continuously monitors the Kernel Ring Buffer memory.

2. Every time your `hello_dev.c` does a `printk`, it "fishes" this message out of memory.

3. It forwards this message into the normal file stream, injecting it into `/var/log/messages` with the `kernel` signature.

### 5.2 Injecting the Control Loop Module into the Kernel

Once compiled, kernel modules receive the `.ko` extension. To be executed, they must be injected into the kernel. For example, the following command must be executed in the LuckFox Pico Mini board's terminal (accessed via the `adb shell` command) and injects the module named `hello_dev.ko` into the kernel.

```bash
insmod hello_dev.ko
```

*(You can run `ls /dev | grep hello` to confirm that the virtual device node has been created).*

## 6. The Service Script (`S99hello_dev`)

In Buildroot, services are located in the `/etc/init.d/` folder and start with `S` (for Start) followed by a number that defines the priority order (99 means it will be the last to start, after networking and SSH are ready).

The big catch here is: **your service will manage the app AND the kernel module together.** Meaning, this service will be responsible for, at each boot of the LuckFox board, injecting your module with the control/acquisition loop into the kernel and running your application as a Daemon. This can be done as follows.

Create a file named **`S99hello_dev`** (without the `.sh` extension) on your PC.

```bash
#!/bin/sh
# Control script for the hello_dev service on LuckFox

# Absolute paths on the board
APP_PATH="/root/hello_luckfox/interface_app"
MOD_PATH="/root/hello_luckfox/hello_dev.ko"
PID_FILE="/var/run/hello_app.pid"

case "$1" in
    start)
        echo "Starting hello_dev daemon..."
        
        # 1. Loads the module into the kernel (silences error if already loaded)
        insmod $MOD_PATH 2>/dev/null
        
        # 2. Starts the app in the background (-b), creates a PID file (-m)
        start-stop-daemon -S -b -m -p $PID_FILE -x $APP_PATH
        echo "OK"
        ;;
        
    stop)
        echo "Stopping hello_dev daemon..."
        
        # 1. Kills the app reading the PID file
        start-stop-daemon -K -p $PID_FILE
        
        # 2. Removes the kernel module safely
        rmmod hello_dev 2>/dev/null
        
        # 3. Cleans up the PID file
        rm -f $PID_FILE
        echo "OK"
        ;;
        
    restart)
        $0 stop
        sleep 1
        $0 start
        ;;
        
    *)
        echo "Usage: $0 {start|stop|restart}"
        exit 1
esac
```

In this script, the important points are: `/root/hello_luckfox/interface_app` (the path on the LuckFox Pico Mini board where the executable responsible for your application will be); `/root/hello_luckfox/hello_dev.ko` (the path on the LuckFox Pico Mini board where the Kernel module responsible for your control/acquisition loop will be); `/var/run/hello_app.pid` (which is the file that will store the unique identification number that Linux gives to every program running in memory).

Once this script is placed inside `/etc/init.d/`, every time your LuckFox Pico Mini board boots, your application and your control/acquisition loop will run automatically.

## 7. Data Exchange Between User-Space and Kernel-Space

Since the control/acquisition loop needs to run inside the Kernel (as the `.ko` module) to guarantee minimal acquisition latency, and your interface runs at the user level, the memory barrier completely separates them. A global variable in the Kernel causes a Segmentation Fault if accessed by user space.

Linux solves this by making the kernel module "pretend" to be a file or a device.

- **Option A: Sysfs (Virtual Files):** Your control module creates virtual directories in the operating system, for example, `/sys/kernel/my_control/`. Inside it, it creates files like `setpoint` and `current_reading`. Your interface simply opens the text file `setpoint`, writes "25.5" and saves. The kernel intercepts this write and updates your loop's internal variable instantly.

- **Option B: Character Device:** Your module creates a device at `/dev/hello_dev`. The interface opens this "device" programmatically and can send complex commands using the `ioctl()` system call, or continuously read entire blocks of data (like acquisition vectors) via `read()`.

Option B, the approach using a Character Device (`/dev/...`), is the gold standard in Linux for exchanging data between user space and the kernel. **This is the approach we use in our example.**

### 7.1 How Data is Sent from Kernel-Space to User-Space

Our solution is an **Asynchronous Signal-Based Communication System** (known in Linux as **FASYNC**).

In modern operating systems, the Kernel and User-Space live in completely isolated memory universes. The Kernel cannot simply "inject" a variable into your application.

Communication happens in **two phases**: first, the Kernel rings the "doorbell" (Signal) warning that there's news. Second, the application opens the door and "pulls" the letter (Read).

Here is the exact step-by-step of how your code makes this happen:

---

#### Step 1: The Daemon signs the "Notification Contract"

In User-Space, before entering the infinite loop, `app.c` needs to tell Linux: *"Hey, I am the owner of the `/dev/hello_dev` device. If it shouts, send the signal to me"*.

It does this in three lines using the `fcntl` file control function:

```c
// [Inside app.c - in main()]

// 1. Tells the system: "When the SIGIO signal arrives, immediately jump to the kernel_interrupt_handler function"
signal(SIGIO, kernel_interrupt_handler);

// 2. Assigns the file to the PID (Process ID) of this application
fcntl(fd, F_SETOWN, getpid());

// 3. Turns on the Asynchronous flag (FASYNC) on this file
int flags = fcntl(fd, F_GETFL);
fcntl(fd, F_SETFL, flags | FASYNC);
```

At the exact moment the last line runs, Linux notifies the Kernel.

#### Step 2: The Kernel registers the App in the Queue

When the app turns on the `FASYNC` flag above, the Kernel is automatically triggered and executes the function you mapped in your `dev_fops` structure.

In `hello_dev.c`, the Kernel takes the request and stores it in a queue called `async_queue` (basically a list of who wants to be notified):

```c
// [Inside hello_dev.c]

static struct fasync_struct *async_queue;

// This function runs invisibly when the app turns on the FASYNC flag
static int dev_fasync(int fd, struct file *file, int mode) {
    // The Linux helper notes the app's PID in our queue
    return fasync_helper(fd, file, mode, &async_queue);
}
```

#### Step 3: The Kernel "Rings the Doorbell"

Time passes. The Kernel timer reaches the moment to send data to the application (in the example, this occurs every 4 seconds) and updates the text in memory. Now it needs to wake up the user application (in the example, the Daemon).

It looks at `async_queue` and fires a homing interrupt missile (the **`SIGIO`** signal) directly to your application's PID:

```c
// [Inside hello_dev.c - in timer_callback()]

// Updates the text in the secure variable
snprintf(kernel_msg, MSG_SIZE, "Kernel packet %d", kernel_counter);

// If there is someone in the waiting queue (our Daemon)...
if (async_queue) {
    // ...rings the doorbell with the SIGIO signal informing that there is data (POLL_IN)
    kill_fasync(&async_queue, SIGIO, POLL_IN);
}
```

#### Step 4: The App "Opens the Door"

In this exact millisecond, no matter what `app.c` was doing (even if it was frozen in the middle of a `sleep(6)`), the operating system pauses the app and immediately throws it to the interrupt function you configured in Step 1.

Inside, the app realizes the doorbell rang and decides to execute the traditional `read()` function to fetch the letter (the data sent by the Kernel):

```c
// [Inside app.c]

void kernel_interrupt_handler(int signum) {
    char buffer[64];

    // The doorbell rang! Let's read the file to get the data
    int bytes_read = read(fd, buffer, sizeof(buffer) - 1);

    if (bytes_read > 0) {
        // ... print to screen ...
    }
}
```

#### Step 5: The Secure Transport (The Bridge)

When the app executes the `read()` above, the Kernel intercepts this command and directs it to your `dev_read` function.

This is where the final magic happens. Since the application does not have permission to read the Kernel's RAM directly, the Kernel needs to package the `kernel_msg` string and send it securely to user space using a shielded function called **`copy_to_user`**.

```c
// [Inside hello_dev.c]

static ssize_t dev_read(struct file *file, char __user *buf, size_t count, loff_t *ppos) {
    // ...

    // Copies the message from the isolated Kernel memory (kernel_msg) 
    // to the memory of the application (buf) that called read().
    ret = copy_to_user(buf, kernel_msg, count);

    // ...
    return count;
}
```

The `read()` in `app.c` finishes, the `buffer` variable now contains the text, and the interrupt function prints the message on your monitor. The app goes back to sleep in the `sleep`, waiting for the next "doorbell ring" from the Kernel in another 4 seconds.

### 7.2 How Data is Sent from User-Space to Kernel-Space

The reverse path — from the Daemon (User-Space) to the Kernel — is considerably simpler and more direct than the asynchronous path we saw earlier.

While the Kernel needed that whole signal system (FASYNC) to "wake up" the app by surprise, the application needs none of that. The Daemon sets the pace. When it wants to speak, it simply "invades" the Kernel (in an authorized way, of course) through a **System Call**.

This process is entirely **synchronous**. Here is the step-by-step anatomy of this traversal, showing the exact code snippets from our example.

---

#### Step 1: The Trigger in User-Space (The Injection)

Inside the `while(1)` of your `app.c`, the Daemon constructs the phrase ("Command X from User-Space") and decides it's time to send it. It uses the native C function called `write()`.

```c
// [Inside app.c - in the main loop]

// Builds the message in the local variable (User-Space memory)
snprintf(msg_to_kernel, sizeof(msg_to_kernel), "Command %d", msg_counter++);

// Executes the System Call requesting a write to the board's virtual file
write(fd, msg_to_kernel, strlen(msg_to_kernel));
```

At this exact moment, your C program pauses. The `write` function is not a simple math function; it's a gateway to the operating system.

#### Step 2: Crossing the Border (Context Switch)

When `write` is called, the CPU switches from **User Mode** (low privilege ring) to **Kernel Mode** (maximum privilege ring). Linux intercepts the request, looks at the virtual file `/dev/hello_dev`, and checks its Driver for who is responsible for handling writes.

It finds the answer in your file operations structure (`file_operations`), which tells it exactly which function to trigger:

```c
// [Inside hello_dev.c]

static const struct file_operations dev_fops = {
    // ...
    .write = dev_write, // "Mr. Linux, if someone calls write(), run this function!"
    // ...
};
```

#### Step 3: The Protection Shield (The Pointer Problem)

Linux executes your `dev_write` function passing the pointer of the original message from the app in the `buf` variable (which has the special `__user` marking).

Here lies a golden rule in Kernel development: **The Kernel never, under any circumstances, trusts a pointer coming from User-Space.** If the Kernel tried to read the `buf` variable directly using a `printf`, your app could maliciously pass the memory address of a system password or a vital area, causing a catastrophic crash (Kernel Panic) or a security flaw.

#### Step 4: The Reverse Secure Transport (`copy_from_user`)

To solve the security problem, the Kernel needs to use the mirror function of the one we saw in reading: **`copy_from_user`**. This function inspects the pointer and copies the data byte by byte to an isolated and secure area within the Kernel itself.

```c
// [Inside hello_dev.c - in the dev_write function]

static ssize_t dev_write(struct file *file, const char __user *buf, size_t count, loff_t *ppos) {
    // 1. Creates a secure space in the Kernel memory
    char user_msg[MSG_SIZE];

    // 2. Safety lock to avoid exceeding the limit
    if (count > MSG_SIZE - 1) count = MSG_SIZE - 1;

    // 3. The Transport! Copies from the dangerous zone (buf) to the safe zone (user_msg)
    if (copy_from_user(user_msg, buf, count)) return -EFAULT;

    // Terminates the string with a null character
    user_msg[count] = '\0';

    // 4. Logs the message that just arrived
    LOG_I(TAG, "<- Received from Daemon: %s", user_msg);

    // Returns the number of bytes written successfully to unpause app.c
    return count;
}
```

#### Step 5: Return to the App

As soon as the `dev_write` function executes the `return count;` command, Linux realizes the operation has finished. The CPU is demoted back to User Mode, the original `write()` function back in `app.c` is unblocked, and your Daemon continues running freely, entering the `sleep(6)`.

## 8. Compiling the Code

The kernel build system requires a specific `Makefile`. It does not compile the code directly but invokes the kernel's own source build system.

In the `Makefile`, the `KDIR` variable must be defined, pointing to the directory containing the kernel sources. Also, the `toolchain` (tools to compile and link the application and kernel module code) must be accessible in the system's `PATH` variable. All this is handled in the following `Makefile`.

```makefile
# ==============================================================================
# Global Variables and Paths
# ==============================================================================
LUCKFOX_SDK_ROOT := $(HOME)/luckfox-pico
KDIR := $(LUCKFOX_SDK_ROOT)/sysdrv/source/objs_kernel

export PATH := $(LUCKFOX_SDK_ROOT)/tools/linux/toolchain/arm-rockchip830-linux-uclibcgnueabihf/bin:$(PATH)

CROSS_COMPILE := arm-rockchip830-linux-uclibcgnueabihf-
CC := $(CROSS_COMPILE)gcc

# ==============================================================================
# File Configuration
# ==============================================================================
KERNEL_SRC := hello_dev.c
KERNEL_OBJ := hello_dev.o
KERNEL_MODULE := hello_dev.ko

APP_SRC := app.c
APP_BIN := interface_app

BUILD_DIR := $(PWD)/build

# ==============================================================================
# Build Rules
# ==============================================================================
.PHONY: all prep kernel_space user_space clean

all: prep kernel_space user_space

prep:
	@mkdir -p $(BUILD_DIR)
	@# Kbuild needs a Kbuild or Makefile in the folder where it runs.
	@# We create a dynamic mini-Makefile inside build/ just for it.
	@echo "obj-m += $(KERNEL_OBJ)" > $(BUILD_DIR)/Kbuild

kernel_space: prep
	@# We copy the C code and headers to build/ for Kbuild to work in there
	@cp $(KERNEL_SRC) $(BUILD_DIR)/
	@cp log_sys.h $(BUILD_DIR)/
	@# We command Kbuild to run pointing the source (M=) to the build/ folder
	$(MAKE) -C $(KDIR) M=$(BUILD_DIR) ARCH=arm CROSS_COMPILE=$(CROSS_COMPILE) modules
	@echo "--> [OK] Kernel module compiled at: $(BUILD_DIR)/$(KERNEL_MODULE)"

user_space: prep
	$(CC) $(APP_SRC) -o $(BUILD_DIR)/$(APP_BIN)
	@echo "--> [OK] Interface executable compiled at: $(BUILD_DIR)/$(APP_BIN)"

clean:
	@rm -rf $(BUILD_DIR)
	@echo "--> [OK] Cleanup complete. Folder $(BUILD_DIR) and all intermediate files removed."
```

To adapt this to your problem, all you need to do is change the variables `LUCKFOX_SDK_ROOT` (location with the LuckFox Pico Mini board SDK), `KERNEL_SRC`, `KERNEL_OBJ`, `KERNEL_MODULE` (source code data for the kernel module) and `APP_SRC` and `APP_BIN` (application data).

## 9. Deploying to the LuckFox Pico Mini Board

Once everything is compiled, the files must be transferred to the LuckFox Pico Mini via `adb`. In our case, this is handled entirely by the `deploy.sh` script. To adapt it, the only changes you will need to make are in the following variables.

```bash
# ==========================================
# Project Configurations (Change only here)
# ==========================================
PROJECT_DIR_NAME="hello_luckfox"
KERNEL_MODULE="hello_dev.ko"
APP_BIN="interface_app"
INIT_SCRIPT="S99hello_dev"
```

## 10. Universal Telemetry System (ESP-IDF Standard)

Developing for embedded systems running Linux — especially when integrating Kernel modules (Hardware) with Daemons in User-Space (Software) — often results in chaotic logs, scattered and difficult to read.

To solve this, we built a **Unified Telemetry System** inspired by the elegance of ESP-IDF. It allows both Kernel code and application code to converse in the same terminal, with the same colors, perfectly synchronized, and most importantly: **with no processing cost for hidden messages**.

### 10.1 How Does It Work Behind the Scenes?

The system consists of just two surgical files:

1. **`log_sys.h` (The Smart Router):** A Header-Only C library that acts at compile time.
   
   - **Context Awareness:** If you include this file in a Kernel module (`.ko`), it uses `printk`. If included in a user app, it uses `syslog`. The syntax for you is always the same.
   
   - **Zero-Overhead Filter:** Uses the GCC preprocessor to destroy unwanted logs. If you set the file level to `WARN`, all `LOG_I` and `LOG_D` are summarily erased before they even become machine code, saving RAM, Flash, and CPU.

2. **`monitor.sh` (The Magnifying Glass):** A shell script executed on the board that monitors the `/var/log/messages` file. It uses a **Project Prefix** (contract) to filter only your messages, cuts out all native Linux "junk" (PIDs, kernel timestamps), and colors the entire line depending on severity (Green for Info, Red for Error, etc.).

---

### 10.2 How We Use It in This Project (Example)

In this application, we created a Kernel module (`hello_dev.c`) that wakes up a Daemon (`app.c`) asynchronously.

Instead of hunting for messages with the `dmesg` command (for the Kernel) and looking at separate log files (for the app), both C files signed the same contract: the prefix `[PROJETO_LUCKFOX]`.

When we run the monitor on the board passing this prefix, the screen delivers a perfect timeline crossing memory boundaries:

```
02:35:19 [Daemon] I (hello_dev_UI) -> Sending to Kernel: Command 18 from User-Space
02:35:19 [Kernel] I (hello_dev_CORE) <- Received from Daemon: Command 18 from User-Space
```

*Messages from the Kernel and the Daemon intersect in the same log, formatted and colored.*

---

### 10.3 How to Use in Your Own Project

This system was designed to be copied and pasted into any new robotics, IoT, or industrial control project. To use it, follow the 3 steps below:

#### Step 1: The Contract at the top of your `.c` file

Before `#include`ing the library, you need to define two fundamental macros: your **Project Prefix** and the **Detail Level** you want to see *in that specific file*.

```c
// 1. Define a unique prefix for your ecosystem (double quotes required)
#define PROJECT_PREFIX "[MOTOR_I2C]"

// 2. Define the compilation level (NONE, ERROR, WARN, INFO, DEBUG, VERBOSE)
#define LOG_LOCAL_LEVEL LOG_LEVEL_INFO

// 3. Only then include the library
#include "log_sys.h"

// 4. (Optional) Create a TAG to know which file is speaking
static const char __attribute__((unused)) *TAG = "CONTROLE_PID";
```

#### Step 2: Write your code

Forget `printf`, `printk`, or `syslog`. Use only the universal ESP-IDF macros anywhere in your code:

```c
LOG_I(TAG, "Motor successfully initialized!");
LOG_W(TAG, "Warning: Current rising to %d mA", current);
LOG_E(TAG, "CRITICAL FAILURE! Axis stalled.");
LOG_D(TAG, "Register pointer: %p", ptr);
```

#### Step 3: Watch the Magic

Deploy your binaries to the board, along with the `monitor.sh` file. To watch the perfectly colored and isolated logs, run the monitor passing your prefix as an argument:

```bash
./monitor.sh "[MOTOR_I2C]"
```

**💡 Golden Tip for Production:** During development, use `LOG_LOCAL_LEVEL LOG_LEVEL_DEBUG` to see everything. When the project goes to the final customer, change just one line to `LOG_LOCAL_LEVEL LOG_LEVEL_WARN`. You won't need to delete a single log line from your code, but the final binary will compile lean, fast, and completely silent until a real error occurs.

## 11. Conclusion

The architecture detailed in this guide addresses the central challenge of embedded computing in Linux systems: reconciling the versatility of a robust operating system with the rigorous determinism required by high-frequency control and instrumentation loops.

By isolating the acquisition and control logic within **Kernel-space** and establishing an asynchronous communication bridge via Character Device and FASYNC signals, we eliminated the latency uncertainties of the scheduler (jitter), ensuring the hardware responds with microsecond precision. In addition, the standardized telemetry system and the automated deployment flow via ADB transform the development environment, traditionally arduous in Linux systems, into a fluid, professional, and highly productive experience.

This document and the associated code are not just an isolated example but a solid and validated foundation for building complex systems on the LuckFox Pico line. We encourage using this material as a boilerplate for new projects, allowing the focus to remain on control logic and innovation, while the communication infrastructure, memory security, and system monitoring remain stable and ready for the production level.

---
![SmartSensing.me Logo](https://smartsensing.me/ssme-logo.png)

## 📝 Description

This project is part of the **SmartSensing.me** ecosystem and goes beyond the basic examples found on the internet. Here, we apply the real fundamentals of high-performance instrumentation engineering and embedded systems.

Unlike superficial content aimed only at clicks, this repository delivers:
- **Novelty:** Original implementations based on almost 30 years of academic experience.
- **Technical Density:** Professional use of the ESP-IDF and FreeRTOS frameworks.
- **Didactics:** Documented and structured code for those seeking real technical evolution.

> "We transform signals from the physical world into digital intelligence, with no shortcuts."

---

## 🛠️ Technologies
- **Target Hardware:** ESP32 / ESP32-S3
- **Framework:** ESP-IDF v5.x
- **Language:** C / C++
- **Simulation:** LTSpice (Sensor Modeling)

---

## 👤 About the Author

**José Alexandre de França** *Adjunct Professor in the Electrical Engineering Department at UEL*

Electrical Engineer with almost three decades of experience in undergraduate and graduate teaching. PhD in Electrical Engineering, researcher in electronic instrumentation, and embedded systems developer. SmartSensing.me is my commitment to elevating the level of technological education in Brazil.

- 🌐 **Website:** [smartsensing.me](https://smartsensing.me)
- 📧 **E-mail:** [info@smartsensing.me](mailto:info@smartsensing.me)
- 📺 **YouTube:** [@smartsensingme](https://youtube.com/@smartsensingme)
- 📸 **Instagram:** [@smartsensing.me](https://instagram.com/smartsensing.me)

---

## 📄 License

This project is licensed under the MIT License. See the [LICENSE](LICENSE) file for details.
