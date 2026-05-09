// 1. Define o Prefixo do Projeto
#define PROJECT_PREFIX "[PROJETO_LUCKFOX]"

// 2. Define o Nível de Detalhe para ESTE arquivo
// Opções: LOG_LEVEL_NONE, ERROR, WARN, INFO, DEBUG
#define LOG_LOCAL_LEVEL LOG_LEVEL_DEBUG

#include "log_sys.h"
#include <linux/fcntl.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/timer.h>
#include <linux/uaccess.h>

#define MSG_SIZE 64

MODULE_LICENSE("GPL");
MODULE_AUTHOR("José Alexandre");
MODULE_DESCRIPTION("Teste Bidirecional /dev/hello_dev");

static const char __attribute__((unused)) *TAG = "hello_dev_CORE";

static struct timer_list my_timer;
static struct fasync_struct *async_queue;
static char kernel_msg[MSG_SIZE];

// =============================================================
// TIMER: Envia mensagem a cada 4 segundos
// =============================================================
static void timer_callback(struct timer_list *t) {
  static int contador_kernel = 1;

  // Rearma o timer para 4 segundos (4000 ms)
  mod_timer(&my_timer, jiffies + msecs_to_jiffies(4000));

  // Atualiza o dado
  snprintf(kernel_msg, MSG_SIZE, "Pacote %d do Kernel", contador_kernel);

  // LOG DE ENVIO (Sinaliza que está mandando a mensagem)
  LOG_D(TAG, "-> Enviando sinal para o Daemon (Tick: %d)", contador_kernel);

  contador_kernel++;

  // Se houver alguém na fila de espera (o Daemon)...
  if (async_queue) {
    // ...toca a campainha com o sinal SIGIO informando que há dados (POLL_IN)
    kill_fasync(&async_queue, SIGIO, POLL_IN);
  }
}

// =============================================================
// READ: Quando o Daemon pede o dado
// =============================================================
// Quando o app executa o read() acima, o Kernel intercepta esse comando e
// direciona para a sua função dev_read.
static ssize_t dev_read(struct file *file, char __user *buf, size_t count,
                        loff_t *ppos) {
  int ret;
  if (count > MSG_SIZE)
    count = MSG_SIZE;

  // Copia a mensagem da memória isolada do Kernel (kernel_msg)
  // para a memória do aplicativo (buf) que chamou o read().
  ret = copy_to_user(buf, kernel_msg, count);
  if (ret)
    return -EFAULT;

  return count;
}

// =============================================================
// WRITE: Recebe mensagem a cada 6 segundos do Daemon
// =============================================================
static ssize_t dev_write(struct file *file, const char __user *buf,
                         size_t count, loff_t *ppos) {
  char user_msg[MSG_SIZE];

  if (count > MSG_SIZE - 1)
    count = MSG_SIZE - 1;
  if (copy_from_user(user_msg, buf, count))
    return -EFAULT;

  user_msg[count] = '\0';

  // LOG DE RECEBIMENTO
  LOG_I(TAG, "<- Recebeu do Daemon: %s", user_msg);

  return count;
}

// Essa função roda invisivelmente quando o app liga a flag FASYNC
static int dev_fasync(int fd, struct file *file, int mode) {
  // O helper do Linux anota o PID do app na nossa fila
  return fasync_helper(fd, file, mode, &async_queue);
}

static int dev_release(struct inode *inode, struct file *file) {
  // Desliga o FASYNC quando fecha o arquivo
  dev_fasync(-1, file, 0);
  return 0;
}

static const struct file_operations dev_fops = {
    .owner = THIS_MODULE,
    .read = dev_read,
    // "Se alguém der um write(), rode esta função (dev_write)!"
    .write = dev_write,
    .fasync = dev_fasync,
    .release = dev_release,
};

static struct miscdevice hello_misc_device = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "hello_dev",
    .fops = &dev_fops,
};

static int __init hello_init(void) {
  if (misc_register(&hello_misc_device))
    return -1;

  snprintf(kernel_msg, MSG_SIZE, "Aguardando...");
  timer_setup(&my_timer, timer_callback, 0);
  mod_timer(&my_timer, jiffies + msecs_to_jiffies(4000)); // Inicia em 4s

  LOG_I(TAG, "Módulo Bidirecional Carregado.");
  return 0;
}

static void __exit hello_exit(void) {
  del_timer_sync(&my_timer);
  misc_deregister(&hello_misc_device);
  LOG_I(TAG, "Módulo Removido.");
}

module_init(hello_init);
module_exit(hello_exit);