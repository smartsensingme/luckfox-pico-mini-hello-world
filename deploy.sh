#!/bin/bash

# ==========================================
# Configurações do Projeto (Altere apenas aqui)
# ==========================================
PROJECT_DIR_NAME="hello_luckfox"
KERNEL_MODULE="hello_dev.ko"
APP_BIN="interface_app"
INIT_SCRIPT="S99hello_dev"

# Caminhos gerados automaticamente
DEST="/root/$PROJECT_DIR_NAME"

# ==========================================
# 1. Compilação
# ==========================================
echo "🔨 [1/3] Compilando o projeto localmente..."
make all

if [ $? -ne 0 ]; then
    echo "❌ Erro na compilação. Deploy abortado."
    exit 1
fi

# ==========================================
# 2. Verificação de Conexão ADB
# ==========================================
echo "🔍 [2/3] Verificando conexão via ADB..."

if ! adb get-state 1>/dev/null 2>&1; then
    echo "⚠️  Placa não detectada."
    echo "⏳  Aguardando conexão (conecte o cabo USB)..."
    adb wait-for-device
fi

echo "✅ Placa conectada!"

# ==========================================
# 3. Transferência (Deploy)
# ==========================================
echo "🚀 [3/3] Iniciando transferência cirúrgica..."

# Cria a pasta de destino principal (onde ficam os binários e o monitor)
adb shell "mkdir -p $DEST"

# Envia APENAS os binários essenciais usando as variáveis
adb push "./build/$KERNEL_MODULE" "$DEST/" > /dev/null
adb push "./build/$APP_BIN" "$DEST/" > /dev/null

# Envia o Monitor Colorido e dá permissão de execução
adb push ./monitor.sh "$DEST/" > /dev/null
adb shell "chmod +x $DEST/monitor.sh"

# ==========================================
# 4. Instalação do Serviço (Daemon)
# ==========================================
echo "⚙️  Instalando o Daemon no sistema..."

# Envia o arquivo do serviço diretamente para a pasta de init do Linux
adb push "./$INIT_SCRIPT" /etc/init.d/ > /dev/null

# Dá permissão de execução para o sistema operacional poder rodá-lo no boot
adb shell "chmod +x /etc/init.d/$INIT_SCRIPT"

echo "✅ Deploy finalizado com sucesso!"
echo "--------------------------------------------------------"
echo "🛠️  Comandos Úteis via ADB:"
echo "   Iniciar Serviço:  adb shell \"/etc/init.d/$INIT_SCRIPT start\""
echo "   Parar Serviço:    adb shell \"/etc/init.d/$INIT_SCRIPT stop\""
echo "   Ver o Monitor:    adb shell \"$DEST/monitor.sh\""
echo "--------------------------------------------------------"