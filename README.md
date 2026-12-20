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
- ✅ **Ajuste de Potencia** - 5 niveles, se puede cambiar con la estufa **apagada o encendida**, verificado leyendo el nivel real
- 🌡️ **Termostato** - Temperatura objetivo (7–40 °C) ajustable desde el panel o Home Assistant, también con la estufa apagada
- 🎬 **Escenas** - Un toque aplica potencia + apagado automático (+ temperatura): «Rápida», «Confort», «Noche» y la tuya
- 🛑 **Apagar al llegar a X °C** - Apagado por temperatura ambiente además del temporizador
- 🧹 **Control avanzado** - «Limpieza final ahora» (sin esperar los 10 min de seguridad) y «Reencender ya» durante la limpieza final
- 🔥 **Consumo estimado de pellets** - Cuenta las horas en cada nivel de potencia y estima kilos y sacos (ajustable)
- 📈 **Panel completo** - Gráfica de 6 h con la línea del objetivo, texto del display de la estufa, ventilador, horas de uso, nº de encendidos y actividad reciente

### Automatización Avanzada
- ⏰ **Programador Semanal** - Hasta 8 entradas por día/hora, con potencia y **duración** (se apaga solo tras X horas)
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

#### Configuración actual: Home Assistant + Tailscale Funnel (sin nube de MQTT)

HiveMQ Cloud Serverless se retira el 31/12/2026. Esta es la alternativa que usa el proyecto ahora (gratis, sin dominio, funciona con CGNAT/Starlink y desde cualquier red):

```
 ESP32 ──MQTT 1883 (LAN)──► Mosquitto (add-on de HA) ◄── MQTT ── Home Assistant
                                                                   ▲ WebSocket de HA
 Panel (servido por HA en /local/estufa/) ──HTTPS──► Tailscale Funnel ──► Home Assistant
```

1. **Mosquitto** (add-on oficial): en su configuración añade un login para el ESP32 (`estufa-esp32`). El ESP32 se conecta por la LAN (`/setup`: IP de HA, puerto `1883`) y no sale a Internet.
2. **Tailscale** (add-on «Tailscale» del repositorio `https://github.com/hassio-addons/repository`): autoriza el equipo con tu cuenta. En la consola de Tailscale activa **MagicDNS**, **HTTPS Certificates** y permite **Funnel** (`"nodeAttrs": [{"target": ["autogroup:member"], "attr": ["funnel"]}]`). En el add-on pon `share_homeassistant: funnel`.
3. **Home Assistant 2026+**: el bloque `http:` del YAML ya no se usa. En *Ajustes → Sistema → Red → Servidor HTTP → Reverse proxy* activa «Trust X-Forwarded-For» y añade `127.0.0.0/8` y `::1/128` como proxies de confianza (si no, el add-on no arranca con «Unable to connect to Home Assistant as reverse proxy»).
4. **Panel**: copia el contenido de [web/](web) a `/config/www/estufa/` de Home Assistant, **pero copia `manifest.ha.webmanifest` con el nombre `manifest.webmanifest` y `index.html` también como `panel.html`** (el manifest usa rutas absolutas y apunta a `panel.html`: Chrome en Android recorta `index.html` de la dirección al crear el acceso directo, y Home Assistant responde 403 en las carpetas). Se abre en `https://<tu-equipo>.<tu-tailnet>.ts.net/local/estufa/panel.html` (o en `http://<ip-de-HA>/local/estufa/panel.html` desde casa). Inicia sesión con tu usuario de Home Assistant: el panel habla con la estufa a través del WebSocket de HA (`mqtt/subscribe` y `mqtt.publish`), así que hace falta un usuario **administrador**. El topic base se puede cambiar con `localStorage.setItem('habase', '...')`.

> **Seguridad**: Funnel publica *todo* Home Assistant en Internet, no solo el panel. Usa una contraseña larga y única y activa la verificación en dos pasos (*Perfil → Seguridad*).

#### Alternativa sin nube: Mosquitto de Home Assistant + Cloudflare Tunnel

Si prefieres un dominio propio (~5-10 €/año) en lugar de Funnel:

```
 ESP32 ──MQTT 1883 (LAN)──► Mosquitto (add-on de HA)
                               ▲ ws://core-mosquitto:1884
                         cloudflared (add-on de HA) ──saliente──► Cloudflare ◄──WSS 443── Panel web
```

1. **Mosquitto** (add-on oficial): crea usuarios `estufa-esp32` y `panel` (Ajustes → Personas → Usuarios, o en la config del add-on). El add-on ya expone MQTT en `1883` y WebSocket en `1884`.
2. **ESP32**: en `/setup` pon la IP del Home Assistant, puerto `1883` y el usuario/clave del ESP32. No sale a Internet: sigue funcionando aunque se caiga la conexión.
3. **Túnel**: añade el dominio a Cloudflare (gratis), crea un túnel en *Zero Trust → Networks → Tunnels*, copia el token en el add-on **Cloudflared** y añade un *Public Hostname* `mqtt.tudominio.com` → servicio `HTTP` `core-mosquitto:1884`. Funciona detrás de Starlink (CGNAT) porque la conexión es saliente, sin VPN y sin abrir puertos.
4. **Panel web**: servidor `mqtt.tudominio.com`, puerto `443`, ruta `/mqtt`, usuario `panel`.
5. **Seguridad**: restringe al usuario `panel` con un ACL de Mosquitto (`/share/mosquitto/acl.conf`): `user panel` / `topic read micronova/<id>/#` / `topic write micronova/<id>/set/#`.

### Topics MQTT

| Topic | Dirección | Contenido |
|-------|-----------|-----------|
| `<base>/availability` | ESP32 → | `online` / `offline` (retenido, last will) |
| `<base>/state` | ESP32 → | JSON de estado (retenido) |
| `<base>/schedule` | ESP32 → | JSON de la programación (retenido) |
| `<base>/event` | ESP32 → | Último aviso (apagado denegado, etc.) |
| `<base>/events` | ESP32 → | Últimos avisos con hora (retenido) |
| `<base>/hist` | ESP32 → | Temperatura de las últimas 6 h en pasos de 5 min (retenido) |
| `<base>/set/power` | → ESP32 | `ON` / `OFF` o `{"on":true,"level":3,"timer":120}` |
| `<base>/set/level` | → ESP32 | `1`..`5` |
| `<base>/set/timer` | → ESP32 | minutos (`0` cancela) |
| `<base>/set/target` | → ESP32 | temperatura objetivo en °C enteros (`7`..`40`) |
| `<base>/set/offat` | → ESP32 | apagar al llegar a X °C de ambiente (`0` cancela) |
| `<base>/set/stove` | → ESP32 | `clean` (limpieza final ya) / `restart` (reencender durante la limpieza final) |
| `<base>/set/sched/enable` | → ESP32 | `ON` / `OFF` |
| `<base>/set/sched/entry` | → ESP32 | `{"i":0,"active":true,"day":1,"hour":7,"minute":30,"power":3,"duration":120}` (`duration` en minutos, `0` = sin apagado) |

La API local (`http://estufa.local/api/state`, `POST /api/set/<comando>`) usa los mismos comandos.

### Actualización OTA y monitorización desde el PC

Sube `.pio/build/esp32dev/firmware.bin` desde `http://estufa.local/update` o, mejor, con el script que comprueba que la estufa no esté ocupada y verifica el MD5 del firmware nuevo:

```bash
pio run
python tools/ota.py --host 192.168.68.84      # IP o estufa.local; --password si has puesto contraseña
```

La primera carga (o si algo sale mal) se hace por USB: `pio run -t upload`. Conviene reservar una IP fija para la estufa en el router.

**WiFi flojo junto a la estufa:** una subida de ~1,3 MB necesita un enlace estable; con poca señal se corta aunque el ping vaya bien. Con firmware ≥ 2.2, `ota.py` pasa solo al modo **por trozos** (`/api/ota/*`: trozos de 2 KB que se reintentan y reanudan, con verificación MD5 al final), o puedes forzarlo con `--chunked`.

`python tools/stovemon.py` vigila el dispositivo y guarda en `logs/` (ignorada por git): `device.log` (log del firmware), `state.jsonl`, `diag.jsonl`, `alerts.log` (reinicios, sin comunicación con la estufa, alarmas, memoria baja…) y `status.txt` (resumen). El log del firmware se guarda en memoria RTC, así que **tras un cuelgue o reinicio sigue ahí el log del arranque anterior**.

Endpoints de diagnóstico (solo lectura salvo indicación): `GET /api/diag` (memoria, pilas de tareas, WiFi, MQTT, contadores del enlace con la estufa, MD5 del firmware), `GET /api/log?since=N`, `GET /api/history` (6 h, 1 muestra/min), `POST /api/dump/start?space=ram|ee&from=0&to=255` + `GET /api/dump` (vuelca memoria de la estufa para mapearla), `POST /api/debug?on=1` (tramas crudas al log) y `POST /api/reboot`. Para investigar cómo responde tu estufa hay `POST /api/debug/key?code=0x50&n=1&gap=600`, que solo acepta las teclas de potencia/temperatura (0x50, 0x54, 0x52, 0x58), nunca la de encendido/apagado, y se niega si la estufa está ocupada. No hay ningún endpoint que escriba direcciones arbitrarias.

> **Seguridad**: sin contraseña de la web (`/setup`), cualquiera en tu WiFi puede usar estos endpoints y actualizar el firmware. Ponla si compartes la red con invitados; las herramientas la aceptan con `--password`.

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
  sched list
  sched set <idx> <active> <day> <hour> <min> <power>

Timer:
  timer <minutos> | timer status | timer cancel

Diagnóstico del enlace:
  comm                    - Lecturas, reintentos, errores de checksum...
  comm debug on|off       - Imprime cada trama enviada/recibida
  ram <dir> | eeprom <dir>
  dump ram|ee [desde] [hasta]   - Tabla de valores (ver "Mapear tu estufa")
```

### Panel web / Home Assistant

Desde el panel (local o remoto) o Home Assistant puedes:
- Encender (con potencia y apagado automático a elegir) y apagar la estufa remotamente
- Ajustar el nivel de potencia, con la estufa apagada o encendida
- Subir/bajar la temperatura objetivo del termostato
- Configurar temporizadores
- Programar encendidos automáticos con potencia y duración (se guardan en memoria no volátil)
- Monitorear temperatura, gráfica, estadísticas y estado, y recibir avisos (p. ej. apagado denegado por seguridad)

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
simstate <código>    # Forzar estado (0-10; 8=sin pellets, 9=fallo encendido, >10=alarma)
simpower <1-5>       # Forzar potencia
simtemp <°C>         # Forzar temperatura
simfail              # El cable "se desconecta" (todas las lecturas fallan)
simrecover           # Recuperar
```

El simulador imita las particularidades de la estufa real: respuestas `[checksum, valor]`, la primera pulsación de potencia solo despierta el display, el nivel nuevo tarda unos segundos en reflejarse y el apagado exige mantener pulsada la tecla ON/OFF.

### Protocolo Micronova

El sistema implementa el protocolo Micronova estándar:
- **Baud Rate**: 1200
- **Configuración**: 8 bits, sin paridad, 2 bits de parada (8N2)
- **Lectura**: se envían `[0x00 (RAM) | 0x20 (EEPROM), dirección]` y la estufa responde **2 bytes: `[checksum, valor]`**, con `checksum = dirección + valor` (módulo 256). El firmware valida cada respuesta, descarta bytes basura y reintenta hasta 3 veces.
- **Escritura**: `[0x80 (RAM) | 0xA0 (EEPROM), dirección, valor, checksum]` con `checksum = suma de los tres anteriores`. No hay respuesta, así que las órdenes se verifican leyendo el estado después.

> Antes se interpretaba el primer byte de la respuesta como dato: el «estado apagado `0x21`» era en realidad el checksum de leer la dirección `0x21` con valor 0, y la temperatura se calculaba con el checksum (salía ~0,5 °C de más).

#### Direcciones RAM Específicas de Esta Estufa

Este proyecto ha sido probado y configurado para un modelo específico de estufa Micronova. Las direcciones pueden **diferir** de otros proyectos (como [philibertc/micronova_controller](https://github.com/philibertc/micronova_controller)).

**Direcciones utilizadas en esta estufa:**

| Dirección | Función | Descripción |
|-----------|---------|-------------|
| `0x21` | Estado | Valor del estado (ver tabla de estados) |
| `0x01` | Temperatura | Temperatura ambiente = valor / 2 (°C) |
| `0xB9` | Potencia (feedback) | Nivel de potencia actual (1-5) ⚠️ **Difiere del original** |
| `0xBA`–`0xC9` | Display | Texto que muestra la estufa («TRABAJO.», «SET POTENCIA»…) |
| `0x37` | Ventilador | Valor × 10 = rpm |
| EEPROM `0x7D` | Termostato | Temperatura objetivo en °C |
| `0x58` | Comandos | Dirección donde se escriben los comandos |

**Estados (valor leído en `0x21`):**

| Valor | Estado | Valor | Estado |
|-------|--------|-------|--------|
| 0 | Apagada | 6 | Limpieza final |
| 1 | Encendiendo | 7 | En espera (temperatura alcanzada) |
| 2 | Cargando pellet | 8 | **Alarma: sin pellets** |
| 3 | Llama presente / ignición | 9 | **Alarma: fallo de encendido** |
| 4 | Funcionando | 10 y superiores | **Otras alarmas** (el código se muestra) |
| 5 | Limpieza de brasero | | |

Los valores 5, 7, 8, 9 y 10 vienen de otros proyectos con estufas Micronova; en tu modelo pueden variar. Si ves un código de alarma nuevo, el firmware lo avisa con su valor.

**Comandos de Control (escritos en dirección 0x58, emulan el mando):**

| Comando | Valor | Acción |
|---------|-------|--------|
| Power ↑ | `0x50` | Subir nivel de potencia |
| Power ↓ | `0x54` | Bajar nivel de potencia |
| ON/OFF | `0x5A` | Apagar: hay que **mantenerlo pulsado** (se envía repetido ~2 s) |
| Temp ↑ | `0x52` | Subir temperatura objetivo 1 °C |
| Temp ↓ | `0x58` | Bajar temperatura objetivo 1 °C |

Encender se hace escribiendo `0x01` en la dirección de estado `0x21`.

**Cómo se cambia la potencia (medido en la estufa real):** la primera pulsación solo abre el menú «SET POTENCIA» y cada pulsación siguiente sube o baja un nivel, esté la estufa apagada o encendida. El firmware envía `|diferencia| + 1` pulsaciones, espera a que el display deje de mostrar el texto del menú (mientras tanto `0xB9` contiene un carácter, no el nivel) y verifica el nivel real, repitiendo si hace falta. Si pides potencia mientras se enciende, se aplica al llegar a «Funcionando».

**Temperatura objetivo:** está en la EEPROM `0x7D` en °C enteros (7–40, da la vuelta de 40 a 7). Mismo mecanismo de menú (primera pulsación abre, las siguientes ±1 °C), pero la EEPROM solo se actualiza cuando el menú se cierra (~9 s tras la última tecla), así que el firmware espera antes de verificar y elige el sentido más corto aprovechando la vuelta. No se envía ningún encendido mientras haya un menú abierto.

El apagado también se verifica (la estufa debe pasar a «Limpieza final») y no se reintenta solo, porque la tecla es un interruptor y una segunda pulsación podría volver a encenderla.

**Estado escrito directamente (medido):** escribir `6` en `0x21` salta a «Limpieza final» en cualquier momento (también antes de los 10 min de seguridad) y escribir `1` durante la limpieza final reenciende. En cambio la limpieza final **no se puede acortar**: escribir `0`, escribirlo en ráfaga o mantener la tecla ON/OFF no la corta (la tecla la reenciende); termina cuando la estufa se enfría. En una estufa que nunca llegó a encenderse acaba en segundos.

#### Mapear tu estufa

Para descubrir direcciones o estados de tu modelo, deja la estufa en un estado concreto y haz `dump ram` (≈40 s). Repite en otro estado y compara las tablas: las direcciones que cambian son las interesantes (`dump ee` hace lo mismo con la EEPROM). Con `comm debug on` ves las tramas crudas.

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
- ✅ **Power Adjustment** - 5 levels, changeable with the stove **off or on**, verified by reading the real level
- 🌡️ **Thermostat** - Target temperature (7–40 °C) from the dashboard or Home Assistant, also while the stove is off
- 🎬 **Scenes** - One tap applies power + auto-off (+ temperature): "Quick", "Comfort", "Night" and your own
- 🛑 **Switch off at X °C** - Switch off by room temperature on top of the timer
- 🧹 **Advanced control** - "Final cleaning now" (without waiting for the 10 min safety time) and "Restart now" during final cleaning
- 🔥 **Estimated pellet use** - Counts the hours at each power level and estimates kilos and bags (adjustable)
- 📈 **Full dashboard** - 6 h chart with the target line, the stove's own display text, fan, hours of use, start count and recent activity

### Advanced Automation
- ⏰ **Weekly Scheduler** - Up to 8 entries per day/time, each with power and **duration** (switches itself off after X hours)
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
| `<base>/event` | ESP32 → | Latest notice (shutdown denied, etc.) |
| `<base>/events` | ESP32 → | Recent notices with timestamps (retained) |
| `<base>/hist` | ESP32 → | Temperature of the last 6 h in 5-minute steps (retained) |
| `<base>/set/power` | → ESP32 | `ON` / `OFF` or `{"on":true,"level":3,"timer":120}` |
| `<base>/set/level` | → ESP32 | `1`..`5` |
| `<base>/set/timer` | → ESP32 | minutes (`0` cancels) |
| `<base>/set/target` | → ESP32 | target temperature in whole °C (`7`..`40`) |
| `<base>/set/offat` | → ESP32 | switch off when the room reaches X °C (`0` cancels) |
| `<base>/set/stove` | → ESP32 | `clean` (final cleaning now) / `restart` (light again during final cleaning) |
| `<base>/set/sched/enable` | → ESP32 | `ON` / `OFF` |
| `<base>/set/sched/entry` | → ESP32 | `{"i":0,"active":true,"day":1,"hour":7,"minute":30,"power":3,"duration":120}` (`duration` in minutes, `0` = no auto-off) |

The local API (`http://estufa.local/api/state`, `POST /api/set/<command>`) uses the same commands.

### OTA updates and monitoring from the PC

Upload `.pio/build/esp32dev/firmware.bin` at `http://estufa.local/update` or, better, use the script, which checks the stove is not busy and verifies the MD5 of the new firmware:

```bash
pio run
python tools/ota.py --host 192.168.68.84      # IP or estufa.local; --password if you set one
```

The first flash (or any recovery) is done over USB: `pio run -t upload`. Reserve a fixed IP for the stove in your router.

**Weak WiFi next to the stove:** a ~1.3 MB upload needs a stable link; with a poor signal it breaks even if ping looks fine. With firmware ≥ 2.2, `ota.py` falls back to **chunked** mode on its own (`/api/ota/*`: 2 KB chunks that are retried and resumed, MD5 verified at the end), or you can force it with `--chunked`.

`python tools/stovemon.py` watches the device and writes to `logs/` (git-ignored): `device.log` (firmware log), `state.jsonl`, `diag.jsonl`, `alerts.log` (reboots, no communication with the stove, alarms, low memory…) and `status.txt` (summary). The firmware log is kept in RTC memory, so **after a hang or reboot the log of the previous boot is still there**.

Diagnostic endpoints (read-only unless noted): `GET /api/diag` (memory, task stacks, WiFi, MQTT, stove-link counters, firmware MD5), `GET /api/log?since=N`, `GET /api/history` (6 h, 1 sample/min), `POST /api/dump/start?space=ram|ee&from=0&to=255` + `GET /api/dump` (reads stove memory to map it), `POST /api/debug?on=1` (raw frames into the log) and `POST /api/reboot`. To study how your stove reacts there is `POST /api/debug/key?code=0x50&n=1&gap=600`, which only accepts the power/temperature keys (0x50, 0x54, 0x52, 0x58), never ON/OFF, and refuses while the stove is busy. There is no endpoint that writes arbitrary addresses.

> **Security**: without a web password (`/setup`), anyone on your WiFi can use these endpoints and update the firmware. Set one if guests share the network; the tools accept it with `--password`.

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
  sched list
  sched set <idx> <active> <day> <hour> <min> <power>

Timer:
  timer <minutes> | timer status | timer cancel

Link diagnostics:
  comm                    - Reads, retries, checksum errors...
  comm debug on|off       - Print every frame sent/received
  ram <addr> | eeprom <addr>
  dump ram|ee [from] [to] - Value table (see "Mapping your stove")
```

### Web dashboard / Home Assistant

From the dashboard (local or remote) or Home Assistant you can:
- Turn the stove on (choosing power and auto-off) and off remotely
- Adjust the power level, stove off or on
- Raise/lower the thermostat target temperature
- Set timers
- Schedule automatic starts with power and duration (stored in non-volatile memory)
- Monitor temperature, chart, statistics and status, and receive notices (e.g. shutdown denied for safety)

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
simstate <code>      # Force state (0-10; 8=no pellets, 9=ignition failure, >10=alarm)
simpower <1-5>       # Force power
simtemp <°C>         # Force temperature
simfail              # The cable is "unplugged" (every read fails)
simrecover           # Recover
```

The simulator mimics the real stove's quirks: `[checksum, value]` answers, the first power key press only wakes the display, the new level shows up a few seconds later, and switching off requires holding the ON/OFF key.

### Micronova Protocol

The system implements the standard Micronova protocol:
- **Baud Rate**: 1200
- **Configuration**: 8 bits, no parity, 2 stop bits (8N2)
- **Read**: send `[0x00 (RAM) | 0x20 (EEPROM), address]`; the stove answers **2 bytes: `[checksum, value]`**, where `checksum = address + value` (mod 256). The firmware validates every answer, tolerates stray bytes and retries up to 3 times.
- **Write**: `[0x80 (RAM) | 0xA0 (EEPROM), address, value, checksum]` with `checksum = sum of the previous three`. There is no answer, so commands are verified by reading the state afterwards.

> The previous version treated the first reply byte as data: the "OFF state `0x21`" was really the checksum of reading address `0x21` with value 0, and the temperature was computed from the checksum (about 0.5 °C too high).

#### Specific RAM Addresses for This Stove

This project has been tested and configured for a specific Micronova stove model. Addresses may **differ** from other projects (such as [philibertc/micronova_controller](https://github.com/philibertc/micronova_controller)).

**RAM addresses used in this stove:**

| Address | Function | Description |
|---------|----------|-------------|
| `0x21` | State | State value (see the state table) |
| `0x01` | Temperature | Ambient temperature = value / 2 (°C) |
| `0xB9` | Power (feedback) | Current power level (1-5) ⚠️ **Differs from original** |
| `0xBA`–`0xC9` | Display | Text shown by the stove ("TRABAJO.", "SET POTENCIA"…) |
| `0x37` | Fan | Value × 10 = rpm |
| EEPROM `0x7D` | Thermostat | Target temperature in °C |
| `0x58` | Commands | Address where commands are written |

**States (value read at `0x21`):**

| Value | State | Value | State |
|-------|-------|-------|-------|
| 0 | Off | 6 | Final cleaning |
| 1 | Starting | 7 | Standby (temperature reached) |
| 2 | Loading pellets | 8 | **Alarm: out of pellets** |
| 3 | Fire present / ignition | 9 | **Alarm: ignition failure** |
| 4 | Working | 10 and above | **Other alarms** (the code is shown) |
| 5 | Brazier cleaning | | |

Values 5, 7, 8, 9 and 10 come from other projects using Micronova stoves; they may differ on your model. If a new alarm code shows up, the firmware reports it with its value.

**Control Commands (written to address 0x58, they emulate the remote):**

| Command | Value | Action |
|---------|-------|--------|
| Power ↑ | `0x50` | Increase power level |
| Power ↓ | `0x54` | Decrease power level |
| ON/OFF | `0x5A` | Switch off: the key must be **held** (sent repeatedly for ~2 s) |
| Temp ↑ | `0x52` | Raise target temperature by 1 °C |
| Temp ↓ | `0x58` | Lower target temperature by 1 °C |

The stove is started by writing `0x01` to the state address `0x21`.

**How power changes work (measured on the real stove):** the first key press only opens the "SET POTENCIA" menu and every following press moves one level up or down, whether the stove is off or on. The firmware sends `|difference| + 1` presses, waits until the display stops showing the menu text (meanwhile `0xB9` holds a character, not the level) and verifies the real level, repeating if needed. A power request made while the stove is igniting is applied once it reaches "Working".

**Target temperature:** stored in EEPROM `0x7D` in whole °C (7–40, wrapping from 40 to 7). Same menu mechanism (first press opens, the next ones move ±1 °C), but the EEPROM is only updated when the menu closes (~9 s after the last key), so the firmware waits before verifying and takes the shorter direction using the wrap-around. A start is never sent while a menu is open.

Shutdown is verified too (the stove must enter "Final cleaning") and is never retried automatically, because the key is a toggle and a second press could switch the stove back on.

**Writing the state directly (measured):** writing `6` to `0x21` jumps to "Final cleaning" at any time (also before the 10 min safety time) and writing `1` during final cleaning lights the stove again. The final cleaning itself **cannot be cut short**: writing `0`, in a burst, or holding ON/OFF does not end it (the key restarts the stove); it ends when the stove has cooled down. On a stove that never got lit it finishes within seconds.

#### Mapping your stove

To discover addresses or states for your model, leave the stove in a given state and run `dump ram` (≈40 s). Repeat in another state and compare the tables: the addresses that change are the interesting ones (`dump ee` does the same for the EEPROM). `comm debug on` shows the raw frames.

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