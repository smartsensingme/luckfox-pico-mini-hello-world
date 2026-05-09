# ==============================================================================
# Variáveis Globais e Caminhos
# ==============================================================================
LUCKFOX_SDK_ROOT := /home/jalexfranca/Documentos/Code/LuckFox-SDK/luckfox-pico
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