![SmartSensing.me Logo](https://smartsensing.me/ssme-logo.png)
# Loop determinístico em uma placa LuckFox Pico Mini B

[Read in English](README.md)

**Problema:** Diferente do desenvolvimento *bare-metal* ou com um RTOS focado no microcontrolador (como se encontra na família ESP32 ou em um STM32 lidando com DSP), o *scheduler* do Linux no núcleo Cortex-A7 do RV1103 é projetado para ser justo com múltiplos processos, o que gera *jitter* (variação de latência) inaceitável para malhas de controle ou sistemas de aquisição de dados de alta frequência.

**Solução:** A melhor alternativa no ecossistema Linux é fugir do "user-space" (onde rodam os aplicativos normais) e ir para o "kernel-space".

- **Como funciona:** Escreve-se a malha de controle em C como um **Módulo de Kernel (.ko)**. Atrela-se a execução do loop diretamente a uma interrupção de hardware (um *hardware timer* do SoC).

- **Prós:** Quando a interrupção dispara, o kernel pausa o que estiver fazendo e executa sua rotina. O determinismo é muito bom (latência na casa dos dezenas de microssegundos).

- **Contras:** Qualquer erro de ponteiro ou *loop* infinito no código causa um *Kernel Panic*, travando a placa inteira. Desenvolver e debugar exige mais cuidado.

Neste documento, discute-se em detalhes: 

- Como preparar o SDK LuckFox para compilar o módulo do Kernel e o programa no user-space.

- Um exemplo prático de como fazer o loop de controle no kernel-space.

- Como fazer a troca de dados entre o loop de controle a as tarefas que rodam no user-space.

- Um sistema de logs eficiente para ajudar na depuração de sistemas que usem a arquitetura proposta neste documento.

## 1. Preparação do SDK LuckFox

### 1.1 Instalar as Dependências

O sistema de build da Rockchip exige alguns pacotes padrão para compilação cruzada e manipulação de device trees. Abra o terminal e instale as ferramentas necessárias:

```bash
sudo apt update
sudo apt install -y git build-essential cmake libncurses5-dev libssl-dev \
                    bison flex gcc-arm-linux-gnueabihf u-boot-tools \
                    device-tree-compiler mtd-utils liblz4-tool \
                    libudev-dev libusb-1.0-0-dev dh-autoreconf \
                    pkg-config libusb-1.0-0 build-essential \
                    python-is-python3 adb
```

### 1.2. Clonar o Repositório

A LuckFox mantém o código oficial no GitHub. Crie ou navegue até um diretório onde você costuma organizar seus projetos e faça o clone. O repositório é um pouco pesado, então pode levar alguns minutos:

```bash
git clone https://github.com/LuckfoxTECH/luckfox-pico.git
cd luckfox-pico
```

*Dica:* Não é necessário usar `--recurse-submodules` na clonagem inicial. Os scripts internos de build farão o download de ferramentas adicionais se necessário.

### 1.3. Configurar a Placa Alvo (Lunch)

O Kernel do Linux é extremamente paranoico. Quando você compila um módulo, o sistema insere nele uma string invisível chamada **Vermagic** (*Version Magic*). Essa string contém a versão exata do kernel, a arquitetura e até o *hash* do *commit* do código-fonte.

- **Quando você compra uma placa nova:** Ela está rodando o *firmware* de fábrica (gravado na China meses atrás).

- **No seu computador atual:** Você vai compilar o módulo usando a SDK que acabou de clonar do GitHub (que possui atualizações, patches e um *hash* diferente).

Quando o `insmod` tentar injetar o módulo que você criar na sua placa nova, o Kernel da placa lê o Vermagic. Se as versões não baterem exatamente 100%, ele aborta a operação para evitar um *Kernel Panic*.

Por isso, não basta compilar apenas seu código do módulo do Kernel. **É necessário compilar todo o sistema que roda na LuckFox Pico Mini para que ele seja 100% compatível com o módulo do Kernel que você compilar na sua máquina.** 

#### A Solução Definitiva

A seguir está o passo a passo de como fazer isso no Zorin OS Linux.

## 2. Atualização do Sistema Linux da LuckFox Pico Mini

Precisamos compilar a imagem completa do sistema na sua SDK e flashear (gravar) a memória da LuckFox. Siga dos passos que seguem.

### 2.1. Compilar a Imagem Completa

Precisamos que a SDK monte o sistema inteiro (U-Boot, Kernel, RootFS) na placa LuckFox.

Abra o terminal na raiz da sua SDK e execute:

```bash
./build.sh lunch
```

Um menu interativo vai aparecer no terminal. Você precisa selecionar a opção correspondente à **LuckFox Pico Mini**. Você verá opções como `luckfox_pico_mini_a` (sem armazenamento flash nativo, boot pelo SD) ou `luckfox_pico_mini_b` (com memória SPI NAND). Digite o número correspondente à sua versão e pressione Enter.

*Aviso: Este processo vai compilar o sistema operacional inteiro. Pode demorar de 10 a 30 minutos dependendo do seu processador.*

Quando terminar, os arquivos finais do sistema operacional estarão reunidos na pasta `output/image`.

### 2.2. Colocar a Placa em Modo MaskRom

Para sobrescrever a memória SPI NAND da Pico Mini B, você precisa colocá-la em modo de gravação:

1. Desconecte o cabo USB da placa.

2. Pressione e **mantenha pressionado** o pequeno botão físico escrito **BOOT** na placa.

3. Conecte o cabo USB no computador.

4. Solte o botão BOOT logo em seguida.

Para confirmar se o seu Zorin OS detectou a placa em modo de gravação, rode:

```bash
lsusb | grep Rockchip
```

*(Você deve ver um dispositivo listado, indicando que ela está pronta para receber o novo firmware).*

### 2.3. Gravação da Imagem Gerada na Placa

Vamos usar o `upgrade_tool`. Esta é a ferramenta proprietária e oficial da Rockchip, fornecida como um binário pronto para Linux. Ela é completa e faz o ciclo inteiro: reconhece a placa em modo MaskRom, formata a memória, envia o *bootloader* temporário e grava a imagem completa (`update.img`) ou partições individuais. Rodando no seu Zorin OS, essa é de longe a opção mais direta e "plug and play".

Primeiro, vamos localizar a ferramenta dentro da pasta `tools/` e garantir que ela tem permissão para ser executada:

```bash
UPGRADE_TOOL=$(find tools/linux/ -name "upgrade_tool" | head -n 1)
chmod +x $UPGRADE_TOOL
```

Agora, execute o comando de *Upgrade Firmware* (`uf`):

```bash
sudo $UPGRADE_TOOL uf output/image/update.img
```

Você verá o progresso da gravação no terminal. Quando chegar a 100% e confirmar o sucesso, basta mandar a placa reiniciar:

```bash
sudo $UPGRADE_TOOL rd
```

A partir desse momento, a placa iniciará com o seu sistema atualizado e o novo kernel da placa aceitará o módulo que você compilar na sua máquina.

## 3. Como Acessar o Sistema Linux Gravado na LuckFox

Na LuckFox Pico (e em muitos sistemas embarcados minimalistas gerados pelo Buildroot), o servidor SSH (geralmente o *Dropbear*) pode não iniciar automaticamente de fábrica. Em vez disso, a Rockchip e a LuckFox utilizam o **ADB (Android Debug Bridge)** como principal ferramenta de comunicação via USB. Neste caso, para acessar o terminal Linux na placa LuckFox devemos fazer o que segue.

1. Instale o ADB no seu Linux (caso já não tenha):
   
   ```bash
   sudo apt update
   sudo apt install adb
   ```

2. Verifique se a placa foi reconhecida pelo ADB:

```bash
   adb devices
```

*(Se aparecer um dispositivo listado, ótimo. Se a lista estiver vazia, force a conexão pelo IP executando: `adb connect 172.32.0.93`).*

3. Entre no terminal da placa:

```
   adb shell
```

Boom! Você deve estar dentro do terminal da LuckFox (com usuário root) sem precisar digitar senha.

## 4. Sua Aplicação Rodando Como *System Daemon*

Em um produto real, você não tem um teclado e um monitor espetados na placa para rodar um `./app`. O sistema precisa ligar, carregar o módulo no kernel e iniciar o aplicativo em segundo plano (*background*) automaticamente, ou permitir que você o controle via rede.

No Zorin OS (e no Ubuntu), você está acostumado com o `systemd` (comandos como `systemctl start meu_app`). Mas a LuckFox Pico, por ser um sistema embarcado minimalista feito com Buildroot, usa o clássico **SysVinit** com o utilitário **`start-stop-daemon`** do BusyBox.

Para transformar o seu projeto em um *Daemon* (serviço) profissional, precisamos trocar os `printf` por logs de sistema. 

Como o aplicativo vai rodar "invisível" em segundo plano, ele não terá um terminal para imprimir os `printf`. Se você deixar os `printf`, os dados vão para o limbo. Precisamos ensinar o app a usar o log central do Linux (o **Syslog**).

Isso é feito através de linhas de código como a que segue.

```c
syslog(LOG_INFO, "Daemon rodando e aguardando sinais do Kernel.");
```

 Essa função envia a mensagem para um processo do sistema operacional chamado `syslogd` (System Logging Daemon), que pega o texto e escreve no arquivo físico `/var/log/messages`.

## 5. Seu Loop de Controle Rodando como Módulo do Kernel

O Kernel não pode usar o `syslog()` porque ele não tem acesso às bibliotecas do User-Space. Quando o seu `hello_dev.c` chama o `printk()`, a mensagem não vai para um arquivo no disco. Ela vai para o **Kernel Ring Buffer**.

- **O que é o Ring Buffer?** É um pedaço de memória RAM circular e minúsculo. Ele é super rápido e blindado. Se ele encher, as mensagens mais antigas são apagadas para dar espaço às novas. É ele que você lê quando digita o comando `dmesg` no terminal.

Para enviar mensagens para o Kernel Ring Buffer, usamos a instrução que segue.

```c
printk(KERN_INFO "[hello_dev] [Kernel] Módulo assíncrono carregado.\n");
```

### 5.1. O Encontro (A Ponte klogd)

Se o Kernel joga a mensagem na RAM e o Syslog joga no arquivo, como as mensagens do Kernel foram parar no arquivo `/var/log/messages`?

Existe um pequeno processo "ponte" no Linux chamado **`klogd`** (Kernel Log Daemon) — ou, no caso do BusyBox da sua LuckFox, o próprio `syslogd` faz esse papel duplo lendo o arquivo especial `/proc/kmsg`.

O trabalho dessa ponte é simples:

1. Ela fica monitorando a memória do Kernel Ring Buffer o tempo todo.

2. Toda vez que o seu `hello_dev.c` faz um `printk`, ela "pesca" essa mensagem da memória.

3. Ela repassa essa mensagem para o fluxo normal de arquivos, injetando-a no `/var/log/messages` com a assinatura `kernel`.

### 5.2 Injetando o Módulo do Loop de Controle Dentro do Kernel

Uma fez compilado, os módulos do kernel recebem a extensão `.ko`. Para serem executados, eles precisam ser injetados dentro do kernel. Por exemplo, o comando que segue deve ser executado no terminal da placa LuckFox Pico Mini (acessado através do comando `adb shell`) e injeta no kernel o módulo chamado `hello_dev.ko`.

```bash
insmod hello_dev.ko
```

*(Você pode rodar `ls /dev | grep hello` para confirmar que o nó do dispositivo virtual foi criado).*

## 6. O Script do Serviço (`S99hello_dev`)

No Buildroot, os serviços ficam na pasta `/etc/init.d/` e começam com `S` (de Start) seguido de um número que define a ordem de prioridade (99 significa que ele será o último a iniciar, após a rede e o SSH estarem prontos).

A grande sacada aqui é: **o seu serviço vai gerenciar o app E o módulo do kernel juntos.** Quer dizer, esse serviço será responsável por, a cada boot da placa LuckFox, injetar seu módulo com o loop de controle/aquisição dentro do módulo do kernel e executar sua aplicação como um `Daemon`. Isto pode ser feito como segue.

Crie um arquivo chamado **`S99hello_dev`** (sem extensão `.sh`) no seu PC.

```bash
#!/bin/sh
# Script de controle do serviço hello_dev para a LuckFox

# Caminhos absolutos na placa
APP_PATH="/root/hello_luckfox/interface_app"
MOD_PATH="/root/hello_luckfox/hello_dev.ko"
PID_FILE="/var/run/hello_app.pid"

case "$1" in
    start)
        echo "Iniciando hello_dev daemon..."
        
        # 1. Carrega o módulo no kernel (silencia o erro se já estiver carregado)
        insmod $MOD_PATH 2>/dev/null
        
        # 2. Inicia o app em background (-b), cria um arquivo com o PID (-m)
        start-stop-daemon -S -b -m -p $PID_FILE -x $APP_PATH
        echo "OK"
        ;;
        
    stop)
        echo "Parando hello_dev daemon..."
        
        # 1. Mata o app lendo o arquivo PID
        start-stop-daemon -K -p $PID_FILE
        
        # 2. Remove o módulo do kernel com segurança
        rmmod hello_dev 2>/dev/null
        
        # 3. Limpa o arquivo PID
        rm -f $PID_FILE
        echo "OK"
        ;;
        
    restart)
        $0 stop
        sleep 1
        $0 start
        ;;
        
    *)
        echo "Uso: $0 {start|stop|restart}"
        exit 1
esac
```

Neste script, os pontos importantes são: `/root/hello_luckfox/interface_app` (o caminho na placa LuckFox Pico Mini, onde estará o executável responsável pela sua aplicação); `/root/hello_luckfox/hello_dev.ko` (o caminho na placa LuckFox Pico Mini, onde estará o módulo do Kernel responsável pela seu loop de controle/aquisição); `/var/run/hello_app.pid` (que é o arquivo que armazenará o número de identificação único que o Linux dá para cada programa que está rodando na memória).

Uma vez que este script esteja dentro de `/etc/init.d/`, toda vez que sua placa LuckFox Pico Mini der o boot, sua aplicação e seu loop de controle aquisição serão executados automaticamente.

## 7. Troca de Dados Entre o User-Space e o Kernel-Space

Como o loop de controle/aquisição precisa rodar dentro do Kernel (como o módulo `.ko`) para garantir latência mínima de aquisição, e a sua interface roda no nível do usuário, a barreira de memória os separa completamente. Uma variável global no Kernel causa *Segmentation Fault* se acessada pelo espaço de usuário.

O Linux resolve isso fazendo o módulo do kernel "fingir" ser um arquivo ou um dispositivo.

- **Opção A: Sysfs (Arquivos Virtuais):** O seu módulo de controle cria diretórios virtuais no sistema operacional, por exemplo, `/sys/kernel/meu_controle/`. Dentro dele, cria arquivos como `setpoint` e `leitura_atual`. Sua interface simplesmente abre o arquivo de texto `setpoint`, escreve "25.5" e salva. O kernel intercepta essa escrita e atualiza a variável interna do seu loop instantaneamente.

- **Opção B: Character Device:** O seu módulo cria um dispositivo em `/dev/loop_controle`. A interface abre esse "dispositivo" via código e pode enviar comandos complexos usando a chamada de sistema `ioctl()`, ou ficar lendo blocos inteiros de dados contínuos (como vetores de aquisição) via `read()`.

A opção B, a abordagem utilizando um *Character Device* (`/dev/...`), é o padrão ouro no Linux para trocar dados entre o espaço de usuário e o kernel. **É essa abordagem que usamos em nosso exemplo.**

### 7.1 Como Ocorre o Envio de Dados do Kernel-Space para o User-Space

Nossa solução é um sistema de **Comunicação Assíncrona Baseada em Sinais** (conhecido no Linux como **FASYNC**).

Em sistemas operacionais modernos, o Kernel e o User-Space vivem em universos de memória completamente isolados. O Kernel não pode simplesmente "injetar" uma variável no seu aplicativo.

A comunicação acontece em **duas fases**: primeiro, o Kernel toca a "campainha" (Sinal) avisando que há novidades. Segundo, o aplicativo abre a porta e "puxa" a carta (Leitura).

Aqui está o passo a passo exato de como o seu código faz isso acontecer:

---

#### Passo 1: O Daemon assina o "Contrato de Notificação"

No User-Space, antes de entrar no loop infinito, o `app.c` precisa avisar ao Linux: *"Ei, eu sou o dono do dispositivo `/dev/hello_dev`. Se ele gritar, mande o sinal para mim"*.

Ele faz isso em três linhas usando a função de controle de arquivos `fcntl`:

```c
// [Dentro do app.c - no main()]

// 1. Diz ao sistema: "Quando o sinal SIGIO chegar, pule imediatamente para a função kernel_interrupt_handler"
signal(SIGIO, kernel_interrupt_handler);

// 2. Assina o arquivo com o PID (Process ID) deste aplicativo
fcntl(fd, F_SETOWN, getpid());

// 3. Liga a flag de Assincronismo (FASYNC) neste arquivo
int flags = fcntl(fd, F_GETFL);
fcntl(fd, F_SETFL, flags | FASYNC);
```

No exato momento em que a última linha roda, o Linux avisa o Kernel.

#### Passo 2: O Kernel cadastra o App na Fila

Quando o app liga a flag `FASYNC` lá em cima, o Kernel é acionado automaticamente e executa a função que você mapeou na sua estrutura `dev_fops`.

No `hello_dev.c`, o Kernel pega o pedido e guarda em uma fila chamada `async_queue` (basicamente uma lista de quem quer ser avisado):

```c
// [Dentro do hello_dev.c]

static struct fasync_struct *async_queue;

// Essa função roda invisivelmente quando o app liga a flag FASYNC
static int dev_fasync(int fd, struct file *file, int mode) {
    // O helper do Linux anota o PID do app na nossa fila
    return fasync_helper(fd, file, mode, &async_queue);
}
```

#### Passo 3: O Kernel "Toca a Campainha"

O tempo passa. O timer do Kernel atinge o momento de enviar dados para a aplicação (no exemplo, isso ocorre a cada 4 segundos) e atualiza o texto na memória. Agora ele precisa acordar o aplicatico do usuário (no exemplo, o Daemon).

Ele olha para a `async_queue` e dispara um míssil teleguiado de interrupção (o sinal **`SIGIO`**) diretamente para o PID do seu aplicativo:

```c
// [Dentro do hello_dev.c - no timer_callback()]

// Atualiza o texto na variável segura
snprintf(kernel_msg, MSG_SIZE, "Pacote %d do Kernel", contador_kernel);

// Se houver alguém na fila de espera (nosso Daemon)...
if (async_queue) {
    // ...toca a campainha com o sinal SIGIO informando que há dados (POLL_IN)
    kill_fasync(&async_queue, SIGIO, POLL_IN);
}
```

#### Passo 4: O App "Abre a Porta"

Neste exato milissegundo, não importa o que o `app.c` estava fazendo (mesmo que estivesse congelado no meio de um `sleep(6)`), o sistema operacional pausa o app e o joga imediatamente para a função de interrupção que você configurou no Passo 1.

Lá dentro, o app percebe que a campainha tocou e decide executar a função `read()` tradicional para buscar a carta (os dados enviados pelo Kernel):

```c
// [Dentro do app.c]

void kernel_interrupt_handler(int signum) {
    char buffer[64];

    // A campainha tocou! Vamos ler o arquivo para pegar os dados
    int bytes_lidos = read(fd, buffer, sizeof(buffer) - 1);

    if (bytes_lidos > 0) {
        // ... imprime na tela ...
    }
}
```

#### Passo 5: O Transporte Seguro (A Ponte)

Quando o app executa o `read()` acima, o Kernel intercepta esse comando e direciona para a sua função `dev_read`.

É aqui que a mágica final acontece. Como o aplicativo não tem permissão de ler a memória RAM do Kernel diretamente, o Kernel precisa empacotar a string `kernel_msg` e enviá-la com segurança para o espaço do usuário usando uma função blindada chamada **`copy_to_user`**.

```c
// [Dentro do hello_dev.c]

static ssize_t dev_read(struct file *file, char __user *buf, size_t count, loff_t *ppos) {
    // ...

    // Copia a mensagem da memória isolada do Kernel (kernel_msg) 
    // para a memória do aplicativo (buf) que chamou o read().
    ret = copy_to_user(buf, kernel_msg, count);

    // ...
    return count;
}
```

O `read()` no `app.c` termina, a variável `buffer` agora contém o texto, e a função de interrupção imprime a mensagem no seu monitor. O app volta a dormir no `sleep`, aguardando a próxima "campainhada" do Kernel em mais 4 segundos.

### 7.2 Como Ocorre o Envio de Dados do User-Space para o Kernel-Space

O caminho reverso — do *Daemon* (User-Space) para o *Kernel* — é consideravelmente mais simples e direto do que o caminho assíncrono que vimos antes.

Enquanto o Kernel precisava de todo aquele sistema de sinais (FASYNC) para "acordar" o app de surpresa, o aplicativo não precisa de nada disso. O *Daemon* é quem dita o ritmo. Quando ele quer falar, ele simplesmente "invade" o Kernel (de forma autorizada, claro) através de uma **System Call** (Chamada de Sistema).

Este processo é totalmente **síncrono**. Aqui está o passo a passo da anatomia dessa travessia, mostrando os exatos trechos de código do nosso exemplo.

---

#### Passo 1: O Gatilho no User-Space (A Injeção)

Dentro do `while(1)` do seu `app.c`, o *Daemon* monta a frase ("Comando X do User-Space") e decide que é a hora de enviá-la. Ele usa a função nativa do C chamada `write()`.

```c
// [Dentro do app.c - no loop principal]

// Monta a mensagem na variável local (memória do User-Space)
snprintf(msg_to_kernel, sizeof(msg_to_kernel), "Comando %d", msg_counter++);

// Executa a System Call solicitando a gravação no arquivo virtual da placa
write(fd, msg_to_kernel, strlen(msg_to_kernel));
```

Neste exato momento, o seu programa em C entra em "pausa". A função `write` não é uma função matemática simples; ela é um portão para o sistema operacional.

#### Passo 2: A Travessia de Fronteira (Context Switch)

Quando o `write` é chamado, a CPU muda de **User Mode** (Anel de privilégio baixo) para **Kernel Mode** (Anel de privilégio máximo). O Linux intercepta o pedido, olha para o arquivo virtual `/dev/hello_dev` e procura no seu *Driver* quem é o responsável por lidar com escritas.

Ele encontra a resposta na sua estrutura de operações de arquivo (`file_operations`), que diz exatamente qual função acionar:

```c
// [Dentro do hello_dev.c]

static const struct file_operations dev_fops = {
    // ...
    .write = dev_write, // "Senhor Linux, se alguém der um write(), rode esta função!"
    // ...
};
```

#### Passo 3: O Escudo de Proteção (O Problema do Ponteiro)

O Linux executa a sua função `dev_write` passando o ponteiro da mensagem original do app na variável `buf` (que tem a marcação especial `__user`).

Aqui existe uma regra de ouro no desenvolvimento de Kernel: **O Kernel nunca, sob nenhuma circunstância, confia em um ponteiro vindo do User-Space.** Se o Kernel tentasse ler a variável `buf` diretamente usando um `printf`, o seu app poderia maliciosamente passar o endereço de memória de uma senha do sistema ou de uma área vital, causando um travamento catastrófico (*Kernel Panic*) ou uma falha de segurança.

#### Passo 4: O Transporte Seguro Inverso (`copy_from_user`)

Para resolver o problema de segurança, o Kernel precisa usar a função espelho daquela que vimos na leitura: **`copy_from_user`**. Essa função inspeciona o ponteiro e copia os dados byte a byte para uma área isolada e segura do próprio Kernel.

```c
// [Dentro do hello_dev.c - na função dev_write]

static ssize_t dev_write(struct file *file, const char __user *buf, size_t count, loff_t *ppos) {
    // 1. Cria um espaço seguro na memória do Kernel
    char user_msg[MSG_SIZE];

    // 2. Trava de segurança para não estourar o limite
    if (count > MSG_SIZE - 1) count = MSG_SIZE - 1;

    // 3. O Transporte! Copia da zona perigosa (buf) para a zona segura (user_msg)
    if (copy_from_user(user_msg, buf, count)) return -EFAULT;

    // Fecha a string com o caractere nulo
    user_msg[count] = '\0';

    // 4. Imprime no log a mensagem que acabou de chegar
    LOG_I(TAG, "<- Recebeu do Daemon: %s", user_msg);

    // Retorna a quantidade de bytes escritos com sucesso para liberar a pausa do app.c
    return count;
}
```

#### Passo 5: O Retorno ao App

Assim que a função `dev_write` executa o comando `return count;`, o Linux percebe que a operação terminou. A CPU é rebaixada de volta para o *User Mode*, a função `write()` original lá no `app.c` é destravada, e o seu *Daemon* continua rodando livremente e entra no `sleep(6)`.

## 8. Compilando o Código

O sistema de build do kernel exige um `Makefile` específico. Ele não compila o código diretamente, mas invoca o sistema de compilação do próprio kernel fonte.

No `Makefile`, deve estar definida a variável `KDIR`, que aponta para o diretório com os fontes do kernel. Também, o `toolchain`, ferramentas para compilar e linkar o código da aplicação e do módulo do kernel deve estar acessível na variável `PATH`do sistema. Tudo isso é resolvido no `Makefile` que segue.

```makefile
# ==============================================================================
# Variáveis Globais e Caminhos
# ==============================================================================
LUCKFOX_SDK_ROOT := $(HOME)/luckfox-pico
KDIR := $(LUCKFOX_SDK_ROOT)/sysdrv/source/objs_kernel

export PATH := $(LUCKFOX_SDK_ROOT)/tools/linux/toolchain/arm-rockchip830-linux-uclibcgnueabihf/bin:$(PATH)

CROSS_COMPILE := arm-rockchip830-linux-uclibcgnueabihf-
CC := $(CROSS_COMPILE)gcc

# ==============================================================================
# Configuração dos Arquivos
# ==============================================================================
KERNEL_SRC := hello_dev.c
KERNEL_OBJ := hello_dev.o
KERNEL_MODULE := hello_dev.ko

APP_SRC := app.c
APP_BIN := interface_app

BUILD_DIR := $(PWD)/build

# ==============================================================================
# Regras de Compilação
# ==============================================================================
.PHONY: all prep kernel_space user_space clean

all: prep kernel_space user_space

prep:
	@mkdir -p $(BUILD_DIR)
	@# O Kbuild precisa de um Kbuild ou Makefile na pasta onde ele roda.
	@# Criamos um mini-Makefile dinâmico dentro de build/ apenas para ele.
	@echo "obj-m += $(KERNEL_OBJ)" > $(BUILD_DIR)/Kbuild

kernel_space: prep
	@# Copiamos o código C e os headers para o build/ para o Kbuild trabalhar lá dentro
	@cp $(KERNEL_SRC) $(BUILD_DIR)/
	@cp log_sys.h $(BUILD_DIR)/
	@# Mandamos o Kbuild rodar apontando a origem (M=) para a pasta build/
	$(MAKE) -C $(KDIR) M=$(BUILD_DIR) ARCH=arm CROSS_COMPILE=$(CROSS_COMPILE) modules
	@echo "--> [OK] Módulo do kernel compilado em: $(BUILD_DIR)/$(KERNEL_MODULE)"

user_space: prep
	$(CC) $(APP_SRC) -o $(BUILD_DIR)/$(APP_BIN)
	@echo "--> [OK] Executável da interface compilado em: $(BUILD_DIR)/$(APP_BIN)"

clean:
	@rm -rf $(BUILD_DIR)
	@echo "--> [OK] Limpeza concluída. Pasta $(BUILD_DIR) e todos os arquivos intermediários removidos."
```

Para adaptar ao seu problema, tudo o que você precisa fazer é é alterar as variável `LUCKFOX_SDK_ROOT`(local com o SDK da placa LuckFox Pico Mini), `KERNEL_SRC`, `KERNEL_OBJ`, `KERNEL_MODULE` (dados do código fonte do módulo do kernel) e `APP_SRC` e `APP_BIN` (dados da aplicação).

## 9. Fazendo o *Deploy* para a Placa LuckFox Pico Mini

Uma vez que tudo esteja compilado, os arquivos devem ser transferidos para a LuckFox Pico Mini via `adb`. No nosso caso, isso é feito completamente pelo script `deploy.sh`. Para adaptá-lo, a única alteração que você precisará fazer será nas variáveis que segue.

```bash
# ==========================================
# Configurações do Projeto (Altere apenas aqui)
# ==========================================
PROJECT_DIR_NAME="hello_luckfox"
KERNEL_MODULE="hello_dev.ko"
APP_BIN="interface_app"
INIT_SCRIPT="S99hello_dev"
```

## 10. Sistema de Telemetria Universal (Padrão ESP-IDF)

Desenvolver para sistemas embarcados rodando Linux — especialmente ao integrar módulos de Kernel (Hardware) com Daemons em User-Space (Software) — geralmente resulta em logs caóticos, espalhados e difíceis de ler.

Para resolver isso, construímos um **Sistema de Telemetria Unificado** inspirado na elegância da ESP-IDF. Ele permite que tanto o código do Kernel quanto o código da aplicação conversem no mesmo terminal, com as mesmas cores, perfeitamente sincronizados e, o mais importante: **sem custo de processamento para mensagens ocultas**.

### 10.1 Como Funciona nos Bastidores?

O sistema é composto por apenas dois arquivos cirúrgicos:

1. **`log_sys.h` (O Roteador Inteligente):** Uma biblioteca *Header-Only* em C que atua em tempo de compilação.
   
   - **Consciência de Contexto:** Se você inclui esse arquivo em um módulo de Kernel (`.ko`), ele usa `printk`. Se inclui em um app de usuário, ele usa `syslog`. A sintaxe para você é sempre a mesma.
   
   - **Filtro Zero-Overhead:** Usa o pré-processador do GCC para destruir logs indesejados. Se você definir o nível do arquivo como `WARN`, todos os `LOG_I` e `LOG_D` são sumariamente apagados antes mesmo de virarem código de máquina, economizando RAM, Flash e CPU.

2. **`monitor.sh` (A Lente de Aumento):** Um script de shell executado na placa que monitora o arquivo `/var/log/messages`. Ele usa um **Prefixo de Projeto** (contrato) para filtrar apenas as suas mensagens, corta todo o "lixo" nativo do Linux (PIDs, timestamps do kernel) e colore a linha inteira dependendo da gravidade (Verde para Info, Vermelho para Erro, etc.).

---

### 10.2 Como Usamos Neste Projeto (Exemplo)

Nesta aplicação, criamos um módulo de Kernel (`hello_dev.c`) que acorda um Daemon (`app.c`) de forma assíncrona.

Ao invés de caçar mensagens com o comando `dmesg` (para o Kernel) e olhar arquivos de log separados (para o app), ambos os arquivos C assinaram o mesmo contrato: o prefixo `[PROJETO_LUCKFOX]`.

Quando rodamos o monitor na placa passando esse prefixo, a tela nos entrega uma linha do tempo perfeita cruzando as fronteiras de memória:

```
02:35:19 [Daemon] I (hello_dev_UI) -> Enviando para o Kernel: Comando 18 do User-Space
02:35:19 [Kernel] I (hello_dev_CORE) <- Recebeu do Daemon: Comando 18 do User-Space
```

*As mensagens do Kernel e do Daemon se cruzam no mesmo log, formatadas e coloridas.*

---

### 10.3 Como Usar no Seu Próprio Projeto

Este sistema foi desenhado para ser copiado e colado em qualquer novo projeto de robótica, IoT ou controle industrial. Para usá-lo, siga os 3 passos abaixo:

#### Passo 1: O Contrato no topo do seu arquivo `.c`

Antes de dar um `#include` na biblioteca, você precisa definir duas macros fundamentais: o **Prefixo do seu projeto** e o **Nível de detalhes** que você quer ver *naquele arquivo específico*.

```c
// 1. Defina um prefixo único para o seu ecossistema (obriga aspas duplas)
#define PROJECT_PREFIX "[MOTOR_I2C]"

// 2. Defina o nível de compilação (NONE, ERROR, WARN, INFO, DEBUG, VERBOSE)
#define LOG_LOCAL_LEVEL LOG_LEVEL_INFO

// 3. Só então inclua a biblioteca
#include "log_sys.h"

// 4. (Opcional) Crie uma TAG para saber qual arquivo está falando
static const char __attribute__((unused)) *TAG = "CONTROLE_PID";
```

#### Passo 2: Escreva o seu código

Esqueça `printf`, `printk` ou `syslog`. Use apenas as macros universais da ESP-IDF em qualquer lugar do seu código:

```c
LOG_I(TAG, "Motor inicializado com sucesso!");
LOG_W(TAG, "Aviso: Corrente subindo para %d mA", corrente);
LOG_E(TAG, "FALHA CRÍTICA! Eixo travado.");
LOG_D(TAG, "Ponteiro do registrador: %p", ptr);
```

#### Passo 3: Assista à Mágica

Faça o deploy dos seus binários para a placa, juntamente com o arquivo `monitor.sh`. Para assistir aos logs perfeitamente coloridos e isolados, execute o monitor passando o seu prefixo como argumento:

```bash
./monitor.sh "[MOTOR_I2C]"
```

**💡 Dica de Ouro para Produção:** Durante o desenvolvimento, use `LOG_LOCAL_LEVEL LOG_LEVEL_DEBUG` para ver tudo. Quando o projeto for para o cliente final, troque apenas uma linha para `LOG_LOCAL_LEVEL LOG_LEVEL_WARN`. Você não precisará apagar nenhuma linha de log do seu código, mas o binário final será compilado enxuto, rápido e completamente silencioso até que um erro real aconteça.

## 11. Conclusão

A arquitetura detalhada neste guia aborda o desafio central da computação embarcada em sistemas Linux: conciliar a versatilidade de um sistema operacional robusto com o determinismo rigoroso exigido por malhas de controle e instrumentação de alta frequência.

Ao isolar a lógica de aquisição e controle dentro do **Kernel-space** e estabelecer uma ponte de comunicação assíncrona via *Character Device* e sinais *FASYNC*, eliminamos as incertezas de latência do escalonador (*jitter*), garantindo que o hardware responda com precisão de microssegundos. Complementarmente, o sistema de telemetria padronizado e o fluxo de *deploy* automatizado via ADB transformam o ambiente de desenvolvimento, tradicionalmente árduo em sistemas Linux, em uma experiência fluida, profissional e altamente produtiva.

Este documento e os códigos associados não são apenas um exemplo isolado, mas sim uma fundação sólida e validada para a construção de sistemas complexos na linha LuckFox Pico. Encoraja-se o uso deste material como um *boilerplate* (modelo base) para novos projetos, permitindo que o foco permaneça na lógica de controle e inovação, enquanto a infraestrutura de comunicação, segurança de memória e monitoramento de sistema permanece estável e pronta para o nível de produção.

---
![SmartSensing.me Logo](https://smartsensing.me/ssme-logo.png)

## 📝 Descrição

Este projeto faz parte do ecossistema **SmartSensing.me** e vai além dos exemplos básicos encontrados na internet. Aqui, aplicamos os fundamentos reais da engenharia de instrumentação e sistemas embarcados de alta performance.

Diferente de conteúdos superficiais voltados apenas para cliques, este repositório entrega:
- **Ineditismo:** Implementações originais baseadas em quase 30 anos de experiência acadêmica.
- **Densidade Técnica:** Uso profissional do framework ESP-IDF e FreeRTOS.
- **Didática:** Código documentado e estruturado para quem busca evolução técnica real.

> "Transformamos sinais do mundo físico em inteligência digital, sem atalhos."

---

## 🛠️ Tecnologias
- **Hardware Target:** ESP32 / ESP32-S3
- **Framework:** ESP-IDF v5.x
- **Linguagem:** C / C++
- **Simulação:** LTSpice (Modelagem de Sensores)

---

## 👤 Sobre o Autor

**José Alexandre de França** *Professor Adjunto no Departamento de Engenharia Elétrica da UEL*

Engenheiro Eletricista com quase três décadas de experiência no ensino de graduação e pós-graduação. Doutor em Engenharia Elétrica, pesquisador em instrumentação eletrônica e desenvolvedor de sistemas embarcados. O SmartSensing.me é o meu compromisso de elevar o nível da educação tecnológica no Brasil.

- 🌐 **Website:** [smartsensing.me](https://smartsensing.me)
- 📧 **E-mail:** [info@smartsensing.me](mailto:info@smartsensing.me)
- 📺 **YouTube:** [@smartsensingme](https://youtube.com/@smartsensingme)
- 📸 **Instagram:** [@smartsensing.me](https://instagram.com/smartsensing.me)

---

## 📄 Licença

Este projeto está sob a licença MIT. Veja o arquivo [LICENSE](LICENSE) para detalhes.