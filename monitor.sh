#!/bin/sh
# ==========================================
# Monitor de Telemetria Universal (Padrão ESP-IDF)
# Uso: ./monitor.sh "[SEU_PREFIXO]"
# ==========================================

PREFIX="$1"

if [ -z "$PREFIX" ]; then
    echo -e "\033[0;31mErro: Prefixo do projeto não fornecido.\033[0m"
    echo "Uso correto: $0 \"[PREFIXO]\""
    exit 1
fi

# Paleta de Cores ESP-IDF
RED='\033[0;31m'
YELLOW='\033[0;33m'
GREEN='\033[0;32m'
RESET='\033[0m'

echo -e "${GREEN}==========================================${RESET}"
echo -e "${GREEN}🔍 Monitorando logs para: ${YELLOW}${PREFIX}${RESET}"
echo -e "${GREEN}Pressione Ctrl+C para sair.${RESET}"
echo -e "${GREEN}==========================================\n${RESET}"

tail -F /var/log/messages | while read -r mes dia hora resto_da_linha; do
    
    case "$resto_da_linha" in
        *"$PREFIX"*)
            
            # Descobre a origem
            if echo "$resto_da_linha" | grep -q "kernel:"; then
                txt_origem="[Kernel]"
            else
                txt_origem="[Daemon]"
            fi

            # Corta a string até o prefixo
            msg_limpa="${resto_da_linha#*"$PREFIX" }"
            
            # Define a cor da linha com base na PRIMEIRA letra da mensagem
            case "$msg_limpa" in
                E*) cor_linha=$RED ;;
                W*) cor_linha=$YELLOW ;;
                I*) cor_linha=$GREEN ;;
                D*) cor_linha=$RESET ;; # Debug fica na cor padrão branca/cinza
                *)  cor_linha=$RESET ;;
            esac
            
            # Aplica a cor no começo e só reseta no final absoluto da string
            echo -e "${cor_linha}${hora} ${txt_origem} ${msg_limpa}${RESET}"
            ;;
    esac
done