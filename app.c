// 1. Define o Prefixo do Projeto
#define PROJECT_PREFIX "[PROJETO_LUCKFOX]"

// 2. Define o Nível de Detalhe para ESTE arquivo
// Opções: LOG_LEVEL_NONE, ERROR, WARN, INFO, DEBUG
#define LOG_LOCAL_LEVEL LOG_LEVEL_DEBUG

#include "log_sys.h"
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char __attribute__((unused)) *TAG = "hello_dev_UI";

int fd;

// =============================================================
// ISR: Executada instantaneamente quando o sinal chega (4 em 4s)
// =============================================================
void kernel_interrupt_handler(int signum) {
  char buffer[64];

  // A campainha tocou (kill_fasync)! Vamos ler o arquivo para pegar os dados.
  int bytes_lidos = read(fd, buffer, sizeof(buffer) - 1);

  if (bytes_lidos > 0) {
    buffer[bytes_lidos] = '\0';
    // LOG DE RECEBIMENTO
    LOG_D(TAG, "<- Recebeu do Kernel: %s", buffer);
  }
}

int main() {
  LOG_I(TAG, "Iniciando Teste Bidirecional...");

  // 1. Abre a conexão explicitamente com o nome do executável
  openlog("interface_app", LOG_PID | LOG_CONS, LOG_USER);

  fd = open("/dev/hello_dev", O_RDWR);
  if (fd < 0) {
    LOG_E(TAG, "Falha ao abrir o dispositivo!");
    return -1;
  }

  // Configura a interrupção assíncrona
  // 1. Diz ao sistema: "Quando o sinal SIGIO chegar, pule imediatamente para a
  // função kernel_interrupt_handler"
  signal(SIGIO, kernel_interrupt_handler);
  // 2. Assina o arquivo com o PID (Process ID) deste aplicativo
  // (Diz ao sistema: "Eu sou o dono deste arquivo, cuide de mim")
  fcntl(fd, F_SETOWN, getpid());
  // 3. Liga a flag de Assincronismo (FASYNC) neste arquivo
  // (Pega as flags atuais e adiciona a flag FASYNC (Assíncrono))
  int flags = fcntl(fd, F_GETFL);
  fcntl(fd, F_SETFL, flags | FASYNC);

  int msg_counter = 1;
  char msg_to_kernel[64];

  // =============================================================
  // LOOP PRINCIPAL: Envia mensagem a cada 6 segundos
  // =============================================================
  while (1) {
    // Monta a mensagem na variável local (memória do User-Space)
    snprintf(msg_to_kernel, sizeof(msg_to_kernel), "Comando %d do User-Space",
             msg_counter++);

    // LOG DE ENVIO
    LOG_D(TAG, "-> Enviando para o Kernel: %s", msg_to_kernel);

    // Executa a System Call solicitando a gravação no arquivo virtual da plac
    write(fd, msg_to_kernel, strlen(msg_to_kernel));

    // Dorme por 6 segundos de forma blindada contra sinais
    // O sleep() retorna os segundos que faltaram se for acordado antes da hora.
    unsigned int tempo_restante = 6;
    while (tempo_restante > 0) {
      tempo_restante = sleep(tempo_restante);
    }
  }

  close(fd);
  closelog();

  return 0;
}