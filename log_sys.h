#ifndef LOG_SYS_H
#define LOG_SYS_H

// =================================================================
// Sistema de Logs Universal (Padrão ESP-IDF)
// Com filtragem rigorosa em TEMPO DE COMPILAÇÃO
// =================================================================

// 1. Definição dos Níveis de Log (Idêntico ao ESP-IDF)
#define LOG_LEVEL_NONE 0
#define LOG_LEVEL_ERROR 1
#define LOG_LEVEL_WARN 2
#define LOG_LEVEL_INFO 3
#define LOG_LEVEL_DEBUG 4
#define LOG_LEVEL_VERBOSE 5

// 2. Se o aplicativo não definir um nível local, o padrão é INFO
#ifndef LOG_LOCAL_LEVEL
#define LOG_LOCAL_LEVEL LOG_LEVEL_INFO
#endif

// 3. Contrato de Prefixo (Fallback vazio se não definido)
#ifndef PROJECT_PREFIX
#define PROJECT_PREFIX ""
#endif

// =================================================================
// 4. Abstração do Transporte (Kernel vs User-Space)
// =================================================================
#ifdef __KERNEL__
#include <linux/printk.h>
#define _PRINT_E(TAG, fmt, ...)                                                \
  printk(KERN_ERR PROJECT_PREFIX " E (%s) " fmt "\n", TAG, ##__VA_ARGS__)
#define _PRINT_W(TAG, fmt, ...)                                                \
  printk(KERN_WARNING PROJECT_PREFIX " W (%s) " fmt "\n", TAG, ##__VA_ARGS__)
#define _PRINT_I(TAG, fmt, ...)                                                \
  printk(KERN_INFO PROJECT_PREFIX " I (%s) " fmt "\n", TAG, ##__VA_ARGS__)
#define _PRINT_D(TAG, fmt, ...)                                                \
  printk(KERN_DEBUG PROJECT_PREFIX " D (%s) " fmt "\n", TAG, ##__VA_ARGS__)
#else
#include <syslog.h>
#define _PRINT_E(TAG, fmt, ...)                                                \
  syslog(LOG_ERR, PROJECT_PREFIX " E (%s) " fmt, TAG, ##__VA_ARGS__)
#define _PRINT_W(TAG, fmt, ...)                                                \
  syslog(LOG_WARNING, PROJECT_PREFIX " W (%s) " fmt, TAG, ##__VA_ARGS__)
#define _PRINT_I(TAG, fmt, ...)                                                \
  syslog(LOG_INFO, PROJECT_PREFIX " I (%s) " fmt, TAG, ##__VA_ARGS__)
#define _PRINT_D(TAG, fmt, ...)                                                \
  syslog(LOG_DEBUG, PROJECT_PREFIX " D (%s) " fmt, TAG, ##__VA_ARGS__)
#endif

// =================================================================
// 5. As Macros Inteligentes (Filtro do Pré-Processador)
// Se o nível for inferior, o GCC substitui por do{}while(0) que evapora na
// compilação
// =================================================================

#if LOG_LOCAL_LEVEL >= LOG_LEVEL_ERROR
#define LOG_E(TAG, fmt, ...) _PRINT_E(TAG, fmt, ##__VA_ARGS__)
#else
#define LOG_E(TAG, fmt, ...)                                                   \
  do {                                                                         \
  } while (0)
#endif

#if LOG_LOCAL_LEVEL >= LOG_LEVEL_WARN
#define LOG_W(TAG, fmt, ...) _PRINT_W(TAG, fmt, ##__VA_ARGS__)
#else
#define LOG_W(TAG, fmt, ...)                                                   \
  do {                                                                         \
  } while (0)
#endif

#if LOG_LOCAL_LEVEL >= LOG_LEVEL_INFO
#define LOG_I(TAG, fmt, ...) _PRINT_I(TAG, fmt, ##__VA_ARGS__)
#else
#define LOG_I(TAG, fmt, ...)                                                   \
  do {                                                                         \
  } while (0)
#endif

#if LOG_LOCAL_LEVEL >= LOG_LEVEL_DEBUG
#define LOG_D(TAG, fmt, ...) _PRINT_D(TAG, fmt, ##__VA_ARGS__)
#else
#define LOG_D(TAG, fmt, ...)                                                   \
  do {                                                                         \
  } while (0)
#endif

#endif // LOG_SYS_H