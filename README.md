# 🔥 Micronova Pellet Stove Controller

<div align="center">

[![License: GPL-3.0](https://img.shields.io/badge/License-GPL%203.0-blue.svg)](https://www.gnu.org/licenses/gpl-3.0)
[![Platform: ESP32](https://img.shields.io/badge/Platform-ESP32-blue.svg)](https://www.espressif.com/en/products/socs/esp32)
[![Framework: Arduino](https://img.shields.io/badge/Framework-Arduino-00979D.svg)](https://www.arduino.cc/)
[![IoT: MQTT](https://img.shields.io/badge/IoT-MQTT%20%2B%20Home%20Assistant-660066.svg)](https://mqtt.org/)

**Advanced remote control and automation system for Micronova-based pellet stoves**

[Features](#-features) • [Hardware](#-hardware) • [Installation](#-installation) • [Documentation](#-project-structure) • [License](#-license)

---

### 🌐 Language / Idioma

**[🇪🇸 Español](#-documentación-en-español)** | **[🇬🇧 English](#-english-documentation)**

</div>

---

# 📖 Documentación en Español

## 🎯 Características

### Control Remoto y Local
- ✅ **Acceso remoto sin abrir puertos** - La estufa se conecta *hacia fuera* a un broker MQTT con TLS: funciona detrás de Starlink (CGNAT)
- ✅ **Panel web / PWA** - Se instala en el móvil; el mismo panel funciona en local (`http://estufa.local`) y en remoto (GitHub Pages)
- ✅ **Home Assistant** - Autodescubrimiento MQTT (interruptor, potencia, temporizador, temperatura, estado)
- ✅ **Configuración sin recompilar** - Portal WiFi de configuración, ajustes en memoria no volátil y actualización OTA
- ✅ **Terminal Serial Interactivo** - Consola VT100 para control y diagnóstico local
- ✅ **Encendido/Apagado Inteligente** - Con protección de tiempo mínimo de funcionamiento
- ✅ **Ajuste de Potencia** - 5 niveles de potencia con retroalimentación en tiempo real

### Automatización Avanzada
- ⏰ **Programador Semanal** - Hasta 8 entradas programables por día/hora
- ⏲️ **Temporizador de Apagado** - Apagado automático después de X minutos
- 🛡️ **Protecciones de Seguridad** - Tiempo mínimo de encendido configurable
- 📊 **Monitoreo de Estado** - Lectura continua de temperatura y estado operativo

### Características Técnicas
- 🔧 **Acceso Directo a Memoria** - Lectura/escritura RAM y EEPROM del controlador
- 🧪 **Modo Simulación** - Testing sin hardware físico
- 🔄 **Multitarea con FreeRTOS** - Operación concurrente y eficiente
- 📝 **Código Modular** - Arquitectura profesional fácilmente extensible

## 🔌 Hardware

### Componentes Principales
- **Microcontrolador**: ESP32 (cualquier modelo con WiFi)
- **Estufa**: Controlador Micronova (protocolo UART 1200 baud, 8N2)
- **Interfaz**: Circuito optoacoplado para aislamiento y adaptación de niveles

### Circuito de Interfaz

El circuito utiliza optoacopladores para adaptar los niveles de voltaje (la estufa usa lógica de 5V y el ESP32 3.3V). Los optoacopladores también implementan cancelación de eco. Para leer valores desde la estufa, es necesario poner el optoacoplador ENABLE_RX en bajo, pero entonces no se enviará más datos al TX de la estufa.

El diseño está basado en el circuito de [philibertc/micronova_controller](https://github.com/philibertc/micronova_controller).

#### Lista de Materiales (BOM)
| Cantidad | Componente | Especificación |
|----------|------------|----------------|
| 2 | Resistencias | 150Ω |
| 1 | Resistencia | 680Ω |
| 1 | Resistencia | 4K7Ω |
| 3 | Optoacopladores | PC817 o EL817 |
| 1 | Módulo Step-Down | Entrada 20V, Salida 5V |

#### Diagrama del Circuito
![Esquema de conexión (Schematic.png)](./Schematic.png)

> Advertencia: Mi esquema es diferente al del repositorio original. Sospecho que el esquemático publicado allí no está correctamente conectado para este caso concreto. Es posible que tengas que ajustar los valores de las resistencias según tu hardware. En mi montaje con PC817, los valores que funcionaron son los que aparecen en la lista de materiales anterior.

Se ha probado y funcionado con la estufa de pellets **Bronpi**; debería funcionar con otras estufas de pellets, siempre que se verifiquen y, en caso necesario, se actualicen las direcciones RAM y los valores de los componentes relevantes.

#### Conexiones ESP32
```
ESP32          Circuito
GPIO 33   -->  RX (desde estufa)
GPIO 32   -->  TX (hacia estufa)
GPIO 27   -->  ENABLE_RX (control RS485)
GND       -->  GND común
```

### Esquema de Conexión
```
┌──────────────┐        ┌──────────────┐        ┌──────────────┐
│              │        │  Optocoupler │        │              │
│    ESP32     │◄──────►│   Circuit    │◄──────►│   Micronova  │
│   (3.3V)     │        │ (Level Shift)│        │   Stove (5V) │
│              │        │              │        │              │
└──────────────┘        └──────────────┘        └──────────────┘
```

## 📥 Instalación

### Requisitos Previos
- [PlatformIO IDE](https://platformio.org/install/ide?install=vscode) (recomendado) o Arduino IDE
- ESP32 board support instalado
- Un broker MQTT con TLS y WebSocket (p. ej. cuenta gratuita de [HiveMQ Cloud](https://www.hivemq.com/mqtt-cloud-broker/)) para el acceso remoto

### Pasos de Instalación

1. **Clonar el repositorio**
   ```bash
   git clone https://github.com/JoseHerrero99/micronova-pellets-stove.git
   cd micronova-pellets-stove
   ```

2. **Compilar y cargar por USB** (la primera vez; después puedes usar OTA)
   ```bash
   pio run --target upload
   ```

   No hay credenciales en el código: WiFi, MQTT y contraseña se configuran en el propio dispositivo (ver [Primer arranque](#primer-arranque)).

3. **Ajustar pines GPIO si es necesario**
   ```cpp
   #define HW_RX_PIN_DEFAULT    33
   #define HW_TX_PIN_DEFAULT    32
   #define HW_EN_RX_PIN_DEFAULT 27
   ```

4. **⚠️ IMPORTANTE: Verificar direcciones RAM para tu modelo de estufa**
   
   Las direcciones RAM pueden variar según el modelo de estufa. Este proyecto usa:
   ```cpp
   #define RAM_ADDR_POWER_FEEDBACK 0xB9  // Feedback de potencia
   #define RAM_ADDR_STATE          0x21  // Estado de la estufa
   #define RAM_ADDR_COMMAND        0x58  // Dirección de comandos
   ```
   
   Si tu estufa no responde correctamente:
   - Prueba cambiar `RAM_ADDR_POWER_FEEDBACK` a `0x34` (usado en otros modelos)
   - Usa el comando de terminal `ram <dirección>` para explorar
   - Consulta la sección [Protocolo Micronova](#protocolo-micronova) más abajo

### Primer arranque

1. Sin WiFi configurada, la estufa abre la red **`Estufa-Setup-xxxxxx`** (clave `pellets1234`, cámbiala en `Config.h`). Conéctate con el móvil: se abre solo la página de configuración (o entra en `http://192.168.4.1/setup`).
2. Indica tu WiFi, los datos del broker MQTT y, si quieres, una contraseña para la web/OTA (usuario `admin`). Pulsa **Guardar y reiniciar**.
3. Desde tu red local, el panel está en **`http://estufa.local`** y la configuración en `/setup`.
4. Si tras un corte de luz el router tarda en arrancar, la estufa reintenta la WiFi cada 30 s y cierra el AP al conectar; mientras tanto el control de la estufa sigue funcionando.

### Acceso remoto (sin abrir puertos)

Starlink usa CGNAT, así que no se pueden abrir puertos. En lugar de eso, el ESP32 abre una conexión *saliente* cifrada a un broker MQTT en la nube y tu móvil se conecta al mismo broker:

```
 ESP32 ──TLS 8883──►  Broker MQTT (HiveMQ Cloud)  ◄──WSS 8884── Panel web / Home Assistant
```

1. Crea un clúster gratuito en HiveMQ Cloud y, en *Access Management*, **dos credenciales**: una para el ESP32 y otra para el panel web (así puedes revocarlas por separado).
2. Introduce en `/setup` del ESP32: servidor (`xxxx.s1.eu.hivemq.cloud`), puerto `8883`, usuario/clave del ESP32 y el topic base (por defecto `micronova/<id>`).
3. **Panel web remoto**: haz fork/push del repo y activa *Settings → Pages → Source: GitHub Actions*. El workflow `.github/workflows/pages.yml` publica la carpeta [web/](web). Abre la URL, introduce servidor, puerto `8884`, credenciales del panel y el mismo topic base. Los datos se guardan solo en tu navegador. Instálalo como app desde el menú del navegador.
4. **Home Assistant**: con la integración MQTT apuntando al mismo broker, aparece solo el dispositivo «Estufa de pellets».

> **Seguridad**: cualquiera con credenciales del broker puede encender la estufa. Usa contraseñas fuertes y, si tu plan lo permite, limita al usuario del panel a publicar en `<base>/set/#` y leer el resto. El ESP32 ignora los mensajes retenidos en `set/*` para que un comando antiguo no vuelva a encender la estufa tras una reconexión, y se mantiene la protección de tiempo mínimo de encendido.

### Topics MQTT

| Topic | Dirección | Contenido |
|-------|-----------|-----------|
| `<base>/availability` | ESP32 → | `online` / `offline` (retenido, last will) |
| `<base>/state` | ESP32 → | JSON de estado (retenido) |
| `<base>/schedule` | ESP32 → | JSON de la programación (retenido) |
| `<base>/event` | ESP32 → | Avisos (apagado denegado, etc.) |
| `<base>/set/power` | → ESP32 | `ON` / `OFF` |
| `<base>/set/level` | → ESP32 | `1`..`5` |
| `<base>/set/timer` | → ESP32 | minutos (`0` cancela) |
| `<base>/set/sched/enable` | → ESP32 | `ON` / `OFF` |
| `<base>/set/sched/entry` | → ESP32 | `{"i":0,"active":true,"day":1,"hour":7,"minute":30,"power":3}` |

La API local (`http://estufa.local/api/state`, `POST /api/set/<comando>`) usa los mismos comandos.

### Actualización OTA

Sube `.pio/build/esp32dev/firmware.bin` desde `http://estufa.local/update`, o usa `pio run -t upload --upload-port estufa.local` (ArduinoOTA). La zona horaria del programador (por defecto Europa/Madrid) se cambia en `/setup`.

> **Migración desde Blynk**: la versión anterior usaba Blynk y fijaba la hora en UTC, por lo que las programaciones se disparaban con la hora UTC. Ahora usan la zona horaria configurada. Las programaciones se guardan en memoria no volátil y sobreviven a reinicios.

## 🖥️ Uso

### Control por Terminal Serial

Conectar a 115200 baud y usar comandos:

```
Comandos Principales:
  help          - Mostrar ayuda completa
  status        - Estado actual de la estufa
  on            - Encender estufa
  off           - Apagar estufa
  power <1-5>   - Establecer nivel de potencia
  temp          - Mostrar temperatura
  
Scheduler:
  sched_list    - Listar programaciones
  sched_set <idx> <active> <day> <hour> <min> <power>
  
Timer:
  timer set <minutos>
  timer cancel
  timer status
```

### Panel web / Home Assistant

Desde el panel (local o remoto) o Home Assistant puedes:
- Encender/apagar la estufa remotamente
- Ajustar nivel de potencia
- Configurar temporizadores
- Programar encendidos automáticos (se guardan en memoria no volátil)
- Monitorear temperatura y estado, y recibir avisos (p. ej. apagado denegado por seguridad)

## 📚 Estructura del Proyecto

```
micronova-pellets/
├── src/
│   ├── main.cpp              # Punto de entrada
│   ├── Application.{h,cpp}       # Arranque y bucle principal
│   ├── Config.h                  # Configuración global
│   ├── Settings.{h,cpp}          # Ajustes persistentes (MQTT, zona horaria, contraseña)
│   ├── StoveController.{h,cpp}   # Lógica principal de control
│   ├── StoveComm.{h,cpp}         # Comunicación hardware UART
│   ├── SimStoveComm.{h,cpp}      # Simulador para testing
│   ├── MqttBridge.{h,cpp}        # MQTT + autodescubrimiento Home Assistant
│   ├── WebUI.{h,cpp}             # Servidor web local, API, setup y OTA
│   ├── RemoteCommands.{h,cpp}    # Validación común de comandos MQTT/web
│   ├── Telemetry.{h,cpp}         # JSON de estado y avisos
│   ├── WiFiManager.{h,cpp}       # WiFi y AP de configuración
│   ├── Scheduler.{h,cpp}         # Programador semanal
│   ├── Terminal.{h,cpp}          # Terminal interactivo
│   └── IStoveComm.h              # Interfaz abstracta
├── web/                      # Panel PWA (se publica en GitHub Pages)
├── .github/workflows/pages.yml
├── platformio.ini            # Configuración PlatformIO
├── LICENSE                   # GPL-3.0
└── README.md                 # Este archivo
```

## 🔧 Desarrollo

### Modo Simulación

Para desarrollo sin hardware real, habilitar en `platformio.ini`:

```ini
build_flags = -DSIMULATION_MODE
```

Comandos de simulación disponibles:
```
sim_state <0-6>      # Forzar estado
sim_power <1-5>      # Forzar potencia
sim_temp <°C>        # Forzar temperatura
sim_fail             # Activar modo falla
sim_recover          # Recuperar de falla
```

### Protocolo Micronova

El sistema implementa el protocolo Micronova estándar:
- **Baud Rate**: 1200
- **Configuración**: 8 bits, sin paridad, 2 bits de parada (8N2)
- **Checksum**: Implementado según especificación Micronova

#### Direcciones RAM Específicas de Esta Estufa

Este proyecto ha sido probado y configurado para un modelo específico de estufa Micronova. Las direcciones pueden **diferir** de otros proyectos (como [philibertc/micronova_controller](https://github.com/philibertc/micronova_controller)).

**Direcciones utilizadas en esta estufa:**

| Dirección | Función | Descripción |
|-----------|---------|-------------|
| `0x21` | Estado | Byte de estado de la estufa (OFF=0x21, WORKING=0x04, etc.) |
| `0x01` | Temperatura | Temperatura ambiente en grados Celsius |
| `0xB9` | Potencia (feedback) | Nivel de potencia actual (1-5) ⚠️ **Difiere del original** |
| `0x58` | Comandos | Dirección donde se escriben los comandos |

**Comandos de Control (escritos en dirección 0x58):**

| Comando | Valor | Acción |
|---------|-------|--------|
| Power + | `0x54` | Incrementar nivel de potencia |
| Power - | `0x50` | Decrementar nivel de potencia |
| ON/OFF | `0x5A` | Encender/Apagar estufa |
| Temp + | `0x52` | Incrementar temperatura objetivo (no usado) |
| Temp - | `0x58` | Decrementar temperatura objetivo (no usado) |

⚠️ **Nota Importante**: La dirección de feedback de potencia (`0xB9`) es **diferente** a la del proyecto original (`0x34`). Si tienes otra estufa Micronova y no funciona, prueba:
1. Cambiar `RAM_ADDR_POWER_FEEDBACK` de `0xB9` a `0x34` en `Config.h`
2. Usar comandos de terminal `ram <addr>` para descubrir las direcciones de tu modelo
3. Verificar que los comandos respondan correctamente

Para más detalles, consulta la documentación completa en `src/Config.h`.

## 🤝 Contribuciones

Las contribuciones son bienvenidas! Por favor:

1. Fork el proyecto
2. Crea una rama para tu feature (`git checkout -b feature/AmazingFeature`)
3. Commit tus cambios (`git commit -m 'Add some AmazingFeature'`)
4. Push a la rama (`git push origin feature/AmazingFeature`)
5. Abre un Pull Request

## 📄 Licencia

Este proyecto está licenciado bajo la **Licencia GPL-3.0** - ver el archivo [LICENSE](LICENSE) para más detalles.

**Autor**: Jose Herrero Ruiz

Este es software libre: puedes redistribuirlo y/o modificarlo bajo los términos de la Licencia Pública General de GNU publicada por la Free Software Foundation, versión 3.
Por favor, **mantén esta nota y el copyright**.

## 🙏 Reconocimientos

- Basado en el trabajo de [philibertc/micronova_controller](https://github.com/philibertc/micronova_controller)
- Comunidad ESP32, Arduino, MQTT y Home Assistant

---

# 📖 English Documentation

## 🎯 Features

### Remote and Local Control
- ✅ **Remote access without opening ports** - The stove connects *outbound* to a TLS MQTT broker, so it works behind Starlink (CGNAT)
- ✅ **Web dashboard / PWA** - Installable on your phone; the same page works locally (`http://estufa.local`) and remotely (GitHub Pages)
- ✅ **Home Assistant** - MQTT auto-discovery (switch, power, timer, temperature, state)
- ✅ **No recompiling to configure** - WiFi setup portal, settings in non-volatile storage and OTA updates
- ✅ **Interactive Serial Terminal** - VT100 console for local control and diagnostics
- ✅ **Smart On/Off Control** - With minimum runtime protection
- ✅ **Power Adjustment** - 5 power levels with real-time feedback

### Advanced Automation
- ⏰ **Weekly Scheduler** - Up to 8 programmable entries per day/time
- ⏲️ **Shutdown Timer** - Automatic shutdown after X minutes
- 🛡️ **Safety Protections** - Configurable minimum on-time
- 📊 **State Monitoring** - Continuous temperature and operational state reading

### Technical Features
- 🔧 **Direct Memory Access** - Read/write controller RAM and EEPROM
- 🧪 **Simulation Mode** - Testing without physical hardware
- 🔄 **FreeRTOS Multitasking** - Concurrent and efficient operation
- 📝 **Modular Code** - Professional architecture, easily extensible

## 🔌 Hardware

### Main Components
- **Microcontroller**: ESP32 (any WiFi-enabled model)
- **Stove**: Micronova controller (UART protocol 1200 baud, 8N2)
- **Interface**: Optocoupler circuit for isolation and level shifting

### Interface Circuit

The circuit uses optocouplers to perform level-shifting (stove uses 5V logic and ESP32 uses 3.3V). The optocouplers also implement echo cancellation. To read values from the stove, the ENABLE_RX optocoupler must be pulled low, but then no data will be sent to the stove's TX anymore.

The circuit is based on the design from [philibertc/micronova_controller](https://github.com/philibertc/micronova_controller).

#### Bill of Materials (BOM)
| Quantity | Component | Specification |
|----------|-----------|---------------|
| 2 | Resistencias | 150Ω |
| 1 | Resistencia | 680Ω |
| 1 | Resistencia | 4K7Ω |
| 3 | Optocouplers | PC817 or EL817 |
| 1 | Step-Down Module | 20V input, 5V output |

#### Circuit Diagram
![Connection schematic (Schematic.png)](./Schematic.png)

> Warning: My schematic differs from the original repository’s schematic. I suspect the one published there may not be correctly connected for this specific setup. You may need to tune the resistor values for your hardware. With PC817, the values that worked for me are the ones listed above in the BOM.

This project has been tested and worked with a **Bronpi** pellet stove; it should work with other pellet stoves provided you verify and, if necessary, update the RAM addresses and relevant component values.

#### ESP32 Connections
```
ESP32          Circuit
GPIO 33   -->  RX (from stove)
GPIO 32   -->  TX (to stove)
GPIO 27   -->  ENABLE_RX (RS485 control)
GND       -->  Common GND
```

### Connection Schematic
```
┌──────────────┐        ┌──────────────┐        ┌──────────────┐
│              │        │  Optocoupler │        │              │
│    ESP32     │◄──────►│   Circuit    │◄──────►│   Micronova  │
│   (3.3V)     │        │ (Level Shift)│        │   Stove (5V) │
│              │        │              │        │              │
└──────────────┘        └──────────────┘        └──────────────┘
```

## 📥 Installation

### Prerequisites
- [PlatformIO IDE](https://platformio.org/install/ide?install=vscode) (recommended) or Arduino IDE
- ESP32 board support installed
- A TLS + WebSocket MQTT broker (e.g. a free [HiveMQ Cloud](https://www.hivemq.com/mqtt-cloud-broker/) account) for remote access

### Installation Steps

1. **Clone the repository**
   ```bash
   git clone https://github.com/JoseHerrero99/micronova-pellets-stove.git
   cd micronova-pellets-stove
   ```

2. **Build and upload over USB** (first time only; later you can use OTA)
   ```bash
   pio run --target upload
   ```

   There are no credentials in the code: WiFi, MQTT and password are configured on the device itself (see [First boot](#first-boot)).

3. **Adjust GPIO pins if necessary**
   ```cpp
   #define HW_RX_PIN_DEFAULT    33
   #define HW_TX_PIN_DEFAULT    32
   #define HW_EN_RX_PIN_DEFAULT 27
   ```

4. **⚠️ IMPORTANT: Verify RAM addresses for your stove model**
   
   RAM addresses may vary by stove model. This project uses:
   ```cpp
   #define RAM_ADDR_POWER_FEEDBACK 0xB9  // Power feedback
   #define RAM_ADDR_STATE          0x21  // Stove state
   #define RAM_ADDR_COMMAND        0x58  // Command address
   ```
   
   If your stove doesn't respond correctly:
   - Try changing `RAM_ADDR_POWER_FEEDBACK` to `0x34` (used in other models)
   - Use terminal command `ram <address>` to explore
   - Check the [Micronova Protocol](#micronova-protocol-1) section below

### First boot

1. With no WiFi configured the stove opens the **`Estufa-Setup-xxxxxx`** network (password `pellets1234`, change it in `Config.h`). Connect with your phone: the setup page opens automatically (or browse to `http://192.168.4.1/setup`).
2. Enter your WiFi, the MQTT broker details and, optionally, a password for the web UI/OTA (user `admin`). Press **Guardar y reiniciar** (save and reboot).
3. On your LAN the dashboard is at **`http://estufa.local`** and the configuration at `/setup`.
4. If the router is slow to boot after a power cut, the stove retries WiFi every 30 s and closes the AP once connected; stove control keeps working meanwhile.

### Remote access (no port forwarding)

Starlink uses CGNAT, so ports cannot be opened. Instead the ESP32 makes an *outbound* encrypted connection to a cloud MQTT broker and your phone connects to the same broker:

```
 ESP32 ──TLS 8883──►  MQTT broker (HiveMQ Cloud)  ◄──WSS 8884── Web dashboard / Home Assistant
```

1. Create a free HiveMQ Cloud cluster and, under *Access Management*, **two credentials**: one for the ESP32 and one for the web dashboard (so they can be revoked independently).
2. In the ESP32 `/setup` page enter: host (`xxxx.s1.eu.hivemq.cloud`), port `8883`, the ESP32 credentials and the base topic (default `micronova/<id>`).
3. **Remote dashboard**: fork/push the repo and enable *Settings → Pages → Source: GitHub Actions*. The `.github/workflows/pages.yml` workflow publishes the [web/](web) folder. Open the URL and enter host, port `8884`, the dashboard credentials and the same base topic. They are stored only in your browser. Install it as an app from the browser menu.
4. **Home Assistant**: with the MQTT integration pointing at the same broker, the "Estufa de pellets" device appears automatically.

> **Security**: anyone with broker credentials can start the stove. Use strong passwords and, if your plan allows it, restrict the dashboard user to publish on `<base>/set/#` and read everything else. The ESP32 ignores retained messages on `set/*` so a stale command can never relight the stove after a reconnect, and the minimum-on-time protection is still enforced.

### MQTT topics

| Topic | Direction | Payload |
|-------|-----------|---------|
| `<base>/availability` | ESP32 → | `online` / `offline` (retained, last will) |
| `<base>/state` | ESP32 → | State JSON (retained) |
| `<base>/schedule` | ESP32 → | Schedule JSON (retained) |
| `<base>/event` | ESP32 → | Notices (shutdown denied, etc.) |
| `<base>/set/power` | → ESP32 | `ON` / `OFF` |
| `<base>/set/level` | → ESP32 | `1`..`5` |
| `<base>/set/timer` | → ESP32 | minutes (`0` cancels) |
| `<base>/set/sched/enable` | → ESP32 | `ON` / `OFF` |
| `<base>/set/sched/entry` | → ESP32 | `{"i":0,"active":true,"day":1,"hour":7,"minute":30,"power":3}` |

The local API (`http://estufa.local/api/state`, `POST /api/set/<command>`) uses the same commands.

### OTA updates

Upload `.pio/build/esp32dev/firmware.bin` at `http://estufa.local/update`, or use `pio run -t upload --upload-port estufa.local` (ArduinoOTA). The scheduler timezone (Europe/Madrid by default) is changed in `/setup`.

> **Migrating from Blynk**: the previous version used Blynk and set the clock to UTC, so schedules fired at UTC time. They now use the configured timezone. Schedules are stored in non-volatile memory and survive reboots.

## 🖥️ Usage

### Serial Terminal Control

Connect at 115200 baud and use commands:

```
Main Commands:
  help          - Show complete help
  status        - Current stove status
  on            - Turn stove on
  off           - Turn stove off
  power <1-5>   - Set power level
  temp          - Show temperature
  
Scheduler:
  sched_list    - List schedules
  sched_set <idx> <active> <day> <hour> <min> <power>
  
Timer:
  timer set <minutes>
  timer cancel
  timer status
```

### Web dashboard / Home Assistant

From the dashboard (local or remote) or Home Assistant you can:
- Turn the stove on/off remotely
- Adjust power level
- Set timers
- Schedule automatic starts (stored in non-volatile memory)
- Monitor temperature and status, and receive notices (e.g. shutdown denied for safety)

## 📚 Project Structure

```
micronova-pellets/
├── src/
│   ├── main.cpp              # Entry point
│   ├── Application.{h,cpp}       # Startup and main loop
│   ├── Config.h                  # Global configuration
│   ├── Settings.{h,cpp}          # Persistent settings (MQTT, timezone, password)
│   ├── StoveController.{h,cpp}   # Main control logic
│   ├── StoveComm.{h,cpp}         # Hardware UART communication
│   ├── SimStoveComm.{h,cpp}      # Simulator for testing
│   ├── MqttBridge.{h,cpp}        # MQTT + Home Assistant discovery
│   ├── WebUI.{h,cpp}             # Local web server, API, setup and OTA
│   ├── RemoteCommands.{h,cpp}    # Shared MQTT/web command validation
│   ├── Telemetry.{h,cpp}         # State JSON and notices
│   ├── WiFiManager.{h,cpp}       # WiFi and setup AP
│   ├── Scheduler.{h,cpp}         # Weekly scheduler
│   ├── Terminal.{h,cpp}          # Interactive terminal
│   └── IStoveComm.h              # Abstract interface
├── web/                      # PWA dashboard (published to GitHub Pages)
├── .github/workflows/pages.yml
├── platformio.ini            # PlatformIO configuration
├── LICENSE                   # GPL-3.0
└── README.md                 # This file
```

## 🔧 Development

### Simulation Mode

For development without real hardware, enable in `platformio.ini`:

```ini
build_flags = -DSIMULATION_MODE
```

Available simulation commands:
```
sim_state <0-6>      # Force state
sim_power <1-5>      # Force power
sim_temp <°C>        # Force temperature
sim_fail             # Enable failure mode
sim_recover          # Recover from failure
```

### Micronova Protocol

The system implements the standard Micronova protocol:
- **Baud Rate**: 1200
- **Configuration**: 8 bits, no parity, 2 stop bits (8N2)
- **Checksum**: Implemented according to Micronova specification

#### Specific RAM Addresses for This Stove

This project has been tested and configured for a specific Micronova stove model. Addresses may **differ** from other projects (such as [philibertc/micronova_controller](https://github.com/philibertc/micronova_controller)).

**RAM addresses used in this stove:**

| Address | Function | Description |
|---------|----------|-------------|
| `0x21` | State | Stove state byte (OFF=0x21, WORKING=0x04, etc.) |
| `0x01` | Temperature | Ambient temperature in Celsius |
| `0xB9` | Power (feedback) | Current power level (1-5) ⚠️ **Differs from original** |
| `0x58` | Commands | Address where commands are written |

**Control Commands (written to address 0x58):**

| Command | Value | Action |
|---------|-------|--------|
| Power + | `0x54` | Increase power level |
| Power - | `0x50` | Decrease power level |
| ON/OFF | `0x5A` | Turn stove on/off |
| Temp + | `0x52` | Increase target temperature (not used) |
| Temp - | `0x58` | Decrease target temperature (not used) |

⚠️ **Important Note**: The power feedback address (`0xB9`) is **different** from the original project (`0x34`). If you have another Micronova stove and it doesn't work, try:
1. Change `RAM_ADDR_POWER_FEEDBACK` from `0xB9` to `0x34` in `Config.h`
2. Use terminal commands `ram <addr>` to discover addresses for your model
3. Verify commands respond correctly

For more details, see the complete documentation in `src/Config.h`.

## 🤝 Contributing

Contributions are welcome! Please:

1. Fork the project
2. Create your feature branch (`git checkout -b feature/AmazingFeature`)
3. Commit your changes (`git commit -m 'Add some AmazingFeature'`)
4. Push to the branch (`git push origin feature/AmazingFeature`)
5. Open a Pull Request

## 📄 License

This project is licensed under the **GPL-3.0 License** - see the [LICENSE](LICENSE) file for details.

**Author**: Jose Herrero Ruiz

This is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 3.
Please **keep this notice and copyright**.

## 🙏 Acknowledgments

- Based on work by [philibertc/micronova_controller](https://github.com/philibertc/micronova_controller)
- ESP32 and Arduino community
- ESP32, Arduino, MQTT and Home Assistant communities

---

<div align="center">

**Made with ❤️ for the pellet stove automation community**

⭐ Star this repo if you find it useful!

</div>