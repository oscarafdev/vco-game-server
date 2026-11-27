# Servidor de VCOnline

[English](README.md)

Emulador de servidor en C++20 para **Voyage Century Online beta 1.21** y el **cliente en inglés de Bounty Bay Online**. El gateway, la autenticación, las dos zonas del mundo, los servicios sociales y el almacenamiento persistente se ejecutan en seis procesos. No requiere .NET.

**Estado:** servidor de desarrollo jugable, con progresión persistente y zonas distribuidas. Su arquitectura permite escalar hacia miles de usuarios concurrentes; una prueba local validó **1.000 conexiones simultáneas**, movimiento y persistencia tras una desconexión simultánea. Todavía no reproduce todo el juego comercial ni está listo para un servicio público de producción.

## Requisitos del cliente

- Cliente para Windows: [Voyage Century Online — Game Client (beta)](https://www.moddb.com/games/voyage-century-online/downloads/game-client-beta).
- Instalador: `voyagecenturyonline1.21.exe`, publicado el 9 de abril de 2007; 1.227.797.048 bytes. La página indica MD5 `f7a4a68811a62b315ea43f1f9eda8fb9`.
- El servidor necesita la carpeta `resource` completa del cliente instalado: geometría, navegación PATH y definiciones INI. Los ejecutables y recursos originales **no están incluidos**.
- La rama `bbo` admite la instalación en inglés de Bounty Bay Online con `Core.exe` versión `2012, 5, 29, 3878`. Usa su propio directorio `voyage/RESOURCE` y perfil de conexión. [Configuración y compatibilidad del cliente BBO](docs/bbo-client.md)
- Los indicadores de misiones, textos del diario y otras funciones visuales también dependen de los INI del cliente. Este repositorio no instala parches, traducciones, cambios de resolución ni adaptadores gráficos del cliente.

Estructura recomendada:

```text
workspace/
├── vco-game-server/          # Este repositorio
└── Client/
    └── voyage/
        ├── Core.exe
        ├── login.ini
        └── resource/
```

Configurar `login.ini` del cliente para la lista de servidores local:

```ini
[0]
ip=127.0.0.1
ip0=127.0.0.1
port=17300
desc=VCOnline
```

En Windows, `./scripts/Play.ps1` abre el cliente de esa estructura, configura temporalmente esta dirección y restaura `login.ini` al salir. Iniciar primero el servidor. También se puede ejecutar `Core.exe` con el argumento literal `$` desde su carpeta de instalación.

La verificación de contraseña está habilitada por defecto (`Authentication.Mode: "password"`). Registrar las cuentas con la herramienta local de administración antes de conectar; los intentos fallidos no registran cuentas ni muestran personajes. La imagen/código de identificación sigue siendo de desarrollo (`0000`). El protocolo beta conserva su cifrado de clave fija y credencial MD5 del cliente; no ofrece seguridad de transporte moderna.

Los comandos de desarrollo se rechazan por defecto. Configurar los permisos de zona en `CommandPermissions` del JSON activo y reiniciar las zonas:

```json
"CommandPermissions": {
  "DevelopmentMode": false,
  "Administrators": ["tu_cuenta_admin"]
}
```

`Administrators` contiene nombres de cuenta, no de personaje. `DevelopmentMode: true` habilita explícitamente las herramientas para todas las cuentas y debe limitarse a pruebas privadas. Esta política autoriza comandos por separado de la autenticación con contraseña.

## Ejecutar con Docker

Requiere Git, Docker Engine/Desktop con contenedores Linux y Compose v2. Instalar o extraer el cliente por separado antes de iniciar las zonas.

Para BBO ENG, usa la rama `bbo` y sigue la [configuración de Compose para BBO](docs/bbo-client.md#docker). Los comandos de abajo inician el servidor de la beta de VCO.

```sh
git clone --branch master https://github.com/oscarafdev/vco-game-server.git
cd vco-game-server
cp config/server.example.json config/server.json
docker compose up -d --build --wait
docker compose ps
docker compose exec storage vco-account create tu_cuenta
docker compose logs --tail 50 zone zone-east
```

Los diagnósticos de protocolo están habilitados por defecto. Se registran automáticamente paquetes, comandos y opciones de NPC desconocidos, manejadores marcados como incompletos, errores de procesamiento y fallos de RPC del gateway. Para consultarlos desde el equipo anfitrión (Python 3, sin instalar paquetes):

```shell
python scripts/protocol_report.py --docker
python scripts/protocol_report.py --docker --reason unhandled --reason unimplemented --json
```

Docker conserva archivos `*.catalog.json` y `*.events.jsonl` con rotación por servicio en el volumen persistente `diagnostics`, montado en `/diagnostics`. Los catálogos mantienen contadores al reiniciar, primera/última aparición, contexto de sesión/escena/NPC, argumentos y muestras binarias limitadas. La escritura es asíncrona; esperar unos dos segundos para ver cambios. El historial toma muestras en las apariciones 1, 2, 4, 8, etc.; el catálogo cuenta cada aparición admitida. Los desbordamientos de cola/categorías y errores de archivo se indican expresamente. Es una lista de investigación observada, no un inventario completo de funcionalidades faltantes. Las acciones silenciosas o asíncronas válidas no se consideran respuestas faltantes. El texto ausente del registro beta de comandos se anota aparte como `routed_as_chat`, ya que el paquete `0x0B` también transporta chat normal.

Sin Docker, usar `python scripts/protocol_report.py --directory logs/protocol`. Configurar `ProtocolDiagnostics.Enabled`, `Directory`, `SampleBytes` (512 por defecto, máximo 4096), `CaptureAmbiguousText` (true por defecto), `QueueLimit`, `MaxIssues` y `MaxLogBytes` en la configuración activa. `VCO_PROTOCOL_DIAGNOSTICS_PATH` reemplaza el directorio. Las muestras pueden contener entradas de prueba; excluir los diagnósticos de Git y eliminar su volumen únicamente cuando ya no haga falta la evidencia.

En PowerShell se puede reemplazar `cp` por `Copy-Item`. La imagen compila el ejecutable y ejecuta las pruebas independientes de recursos originales. Para agregar las pruebas sobre geometría original del cliente:

```powershell
./scripts/Build.ps1
```

Usar `./scripts/Build.ps1 -WithBboResources` para incluir también las pruebas
con recursos originales BBO. Establecer `VCO_BBO_RESOURCE_PATH` si la instalación
está en otra ubicación. Estas compilaciones aisladas ejecutan pruebas automáticas
sin abrir el juego ni desplegar los servicios.

El montaje de recursos predeterminado es `../Client/voyage/resource`. Para otra instalación, crear un archivo `.env` ignorado por Git antes de iniciar Compose:

```dotenv
VCO_RESOURCE_PATH=D:/Games/VoyageCentury/resource
VCO_LIST_PORT=17300
VCO_GAME_PORT=17301
VCO_PUBLIC_ADDRESS=127.0.0.1
```

Usar una ruta accesible desde el host de Docker. Para `Build.ps1`, establecer la misma ruta en las variables de entorno de la terminal si difiere de la predeterminada. Mantener `ResourcePath` de la configuración del contenedor en `/client/resource`.

| Servicio | Valor predeterminado |
| --- | --- |
| Lista de servidores | `127.0.0.1:17300` |
| Conexión del juego | `127.0.0.1:17301` |
| Servicios internos | Red privada de Compose, sin puertos publicados |
| Base de datos | `/state/vconline.sqlite` en el volumen `vconline-cpp_state` |

Los puertos públicos se enlazan a loopback por defecto. `VCO_PUBLIC_ADDRESS` cambia la IPv4 anunciada al cliente, no la dirección de escucha del host. Publicar en Internet requiere configurar la red y completar la seguridad indicada más abajo.

Para actualizar desde Windows, compilar y cerrar ordenadamente todas las zonas antes de reemplazar almacenamiento:

```powershell
./scripts/Deploy.ps1
# Opcional: volver a desplegar al cambiar las fuentes
./scripts/Deploy.ps1 -Watch
```

Actualización manual equivalente:

```sh
docker compose build
docker compose stop gateway
docker compose stop zone zone-east
docker compose stop auth social
docker compose up -d --no-build --wait
```

Apagar conservando las cuentas:

```sh
docker compose stop gateway
docker compose stop zone zone-east
docker compose stop auth social
docker compose down
```

No agregar `--volumes` a `down` salvo que se quiera eliminar la base de datos. Respaldar el volumen persistente antes de actualizar.

## Ejecutar sin Docker

Compilar en Linux/WSL2 con Debian 12 o una distribución Ubuntu compatible y soporte de C++20. La compilación nativa con MSVC todavía no está verificada. El cliente Windows puede conectarse al servidor Linux/WSL.

Después de compilar, sigue la [configuración de BBO](docs/bbo-client.md#without-docker) para conectar el cliente en inglés.

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build libasio-dev \
  nlohmann-json3-dev libssl-dev libsqlite3-dev
```

Requiere CMake 3.25+, nlohmann-json 3.11+, Asio independiente, OpenSSL 3 con su proveedor legacy disponible y SQLite3. Desde la raíz del repositorio:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
# Reemplazar por la ruta de recursos del cliente instalado
VCO_RESOURCE_PATH="$(realpath ../Client/voyage/resource)" \
  ctest --test-dir build --output-on-failure
cp config/server.local.example.json config/server.local.json
mkdir -p runtime
# Configurar ResourcePath en server.local.json y registrar una cuenta
./build/vco-account --config config/server.local.json create tu_cuenta
```

Editar `config/server.local.json`: indicar los recursos en `ResourcePath`, una ubicación escribible en `DatabasePath` y la IPv4 accesible para el cliente en `PublicAddress`. La plantilla local utiliza puertos distintos para ambas zonas en una misma máquina. La variable de entorno anterior configura las pruebas; los servicios leen `ResourcePath` del JSON.

Ejecutar los siguientes comandos en **seis terminales separadas**, en este orden y desde la raíz del repositorio. Esperar el mensaje `ready` de cada servicio antes de iniciar sus dependientes:

```sh
# 1. Almacenamiento
./build/vco-service --role storage --config config/server.local.json
# 2. Autenticación
./build/vco-service --role auth --config config/server.local.json
# 3. Social
./build/vco-service --role social --config config/server.local.json
# 4. Zona principal
./build/vco-service --role zone --config config/server.local.json
# 5. Zona de Alejandría
./build/vco-service --role zone --zone zone-east --config config/server.local.json
# 6. Gateway
./build/vco-service --role gateway --config config/server.local.json
```

Los puertos del cliente son `17300` y `17301`; los internos, `7401`–`7405`. Mantener privados los puertos internos. Los endpoints configuran destinos, no reglas de firewall ni autenticación RPC. Para distribuir entre máquinas, configurar direcciones accesibles y asignar escenas mediante `ZoneRouting`.

Detener con Ctrl+C/SIGTERM en este orden: gateway, ambas zonas, autenticación/social y almacenamiento al final. Esperar el cierre ordenado de cada proceso. Las cuentas nativas quedan en `runtime/vconline.sqlite`, separadas del volumen de Docker.

## Cuentas y modos de autenticación

`vco-account create` solicita la contraseña sin mostrarla en la terminal. Usar entre 1 y 31 caracteres ASCII imprimibles para esta beta. La clave se lee desde stdin, nunca desde argumentos de línea de comandos. Ejecutar la herramienta en el host de almacenamiento con la configuración de su base activa.

```sh
# Docker: acceso local de administración, sin registro público
docker compose exec storage vco-account create tu_cuenta
docker compose exec storage vco-account reset tu_cuenta
# Linux/WSL nativo
./build/vco-account --config config/server.local.json create tu_cuenta
./build/vco-account --config config/server.local.json reset tu_cuenta
```

`create` rechaza sobrescribir credenciales y permite registrar una cuenta de desarrollo existente sin alterar personajes, objetos, dinero ni revisiones de la cuenta. `reset` exige una cuenta registrada, cambia la revisión de su credencial y bloquea logins pendientes con una revisión anterior. Las sesiones de juego ya conectadas deben cerrarse por separado. El nombre de cuenta no distingue mayúsculas; la contraseña sí.

Los verificadores almacenados usan PBKDF2-HMAC-SHA256 con 600.000 iteraciones y sal aleatoria independiente, según la [guía de almacenamiento de contraseñas de OWASP](https://cheatsheetseries.owasp.org/cheatsheets/Password_Storage_Cheat_Sheet.html). No se guarda la contraseña ni el digest reutilizable del cliente beta. La comprobación se ejecuta fuera del bucle de red, con dos trabajadores y un máximo de 32 solicitudes admitidas.

Solo para pruebas privadas, `"Authentication": {"Mode": "development"}` permite cuentas no registradas sin verificar contraseña. **Las cuentas registradas siguen exigiendo la clave correcta incluso en desarrollo.** El modo normal/password nunca registra cuentas durante el primer login. No hay cuenta ni contraseña de producción predeterminadas.

La prueba registrada de 1.000 conexiones utilizó autenticación de desarrollo; no mide el rendimiento del login con contraseña. Quedan pendientes el registro/recuperación de autoservicio, mayores controles de abuso y la seguridad de transporte moderna.

El acceso con contraseña correcta, el rechazo de clave incorrecta, la edición de los campos y la corrección/reintento tras un rechazo sin reiniciar el juego se verificaron en el cliente original. El servidor no instala parches de compatibilidad del cliente.

## Checklist implementado

Los puntos marcados describen el alcance y contenido disponibles; no representan todo el catálogo comercial.

### Ejecución, persistencia y escalabilidad

- [x] Servicios C++20 de gateway, autenticación, zonas, social y almacenamiento.
- [x] Despliegue Docker con seis servicios, comprobaciones de salud, volumen persistente y cierre ordenado.
- [x] TCP asíncrono, encuadre e identidad beta, paquetes fragmentados, colas limitadas y escrituras agrupadas.
- [x] Estado de jugador/cuenta con propietario actor, buzones de comandos y tick autoritativo de 50 ms (20 Hz).
- [x] Comandos de desarrollo/GM cerrados por defecto, lista de cuentas autorizadas, modo privado de desarrollo explícito y validación al cambiar de zona.
- [x] Distribución configurable por escenas; Alejandría separada de Atenas, océano y prólogo.
- [x] Transferencia entre zonas manteniendo la conexión, salud, recargas, entradas pendientes, estado social y destino guardado.
- [x] Propiedad exclusiva de cuentas, tokens que invalidan al propietario anterior, revisiones y recuperación de transferencias interrumpidas.
- [x] SQLite WAL, trabajador asíncrono, guardados durables agrupados, transferencias atómicas entre cuentas y deduplicación durable de comandos.
- [x] Reintentos seguros de solicitudes rechazadas explícitamente antes de aplicarse; sin repetir ciegamente escrituras inciertas.
- [x] Índice de escenas y búsqueda espacial para candidatos de IA terrestre, conservando visibilidad y alcances existentes.
- [x] Métricas de tick, colas y almacenamiento.
- [x] Prueba local: 1.000 conexiones, dos zonas, cuatro escenas, 60 segundos, 250 personajes con movimiento confirmado, cero desconexiones inesperadas, 1.000 cuentas guardadas y ninguna sesión retenida tras el cierre simultáneo.
- [x] Pruebas automatizadas de protocolo, juego, concurrencia, persistencia y recuperación. Los casos de recursos originales necesitan los archivos del cliente.

La separación de zonas permite escalar hacia miles de usuarios. La prueba local no garantiza capacidad para varios miles de jugadores combatiendo. La visibilidad de jugadores todavía abarca toda la escena; faltan el filtrado espacial de replicación, la distribución dinámica, el almacenamiento replicado y la recuperación automática de servicios.

### Personajes, mundo y progresión

- [x] Login beta con contraseña, selección/creación de personajes, estado inicial y reconexión.
- [x] Ventana bancaria original con importes elegidos para depósitos/retiros, saldos sincronizados, autorización por NPC/distancia y fondos persistentes. Ver [banco nativo](docs/native-bank.md) para el alcance de validación.
- [x] Perfil BBO ENG separado para login/entrada al mundo, cuatro personajes, respuesta al ping nativo, lectura de INI binarios originales y despliegue Docker aislado. Ver [alcance BBO](docs/bbo-client.md).
- [x] Compatibilidad entre cara, esqueleto y cuerpo originales, modelos de equipamiento por sexo y reparación persistente de apariencias guardadas incompatibles. La compatibilidad local del cliente corrige el recorte de cabezas, muestra las biografías originales durante la creación y restaura el nombre seleccionado en el control de información. Las estadísticas detalladas de la ficha siguen en investigación. Ver [apariencia del cliente](docs/character-appearance.md).
- [x] Descripciones originales de las ciudades en creación, con el identificador numérico elegido conservado al reconectar. La compatibilidad local del cliente original mantiene las siete habilidades de creación dentro de su lista desplazable y corrige los recortes de los diez nombres de ciudades.
- [x] Registro/restablecimiento local de cuentas, verificadores PBKDF2 con sal, comprobación asíncrona limitada, revisiones de credenciales y autenticación de desarrollo explícita.
- [x] Habilidades iniciales, hotbar predeterminada, equipo, propiedades y paquetes de estado nativos.
- [x] Superficies GM originales, obstáculos PATH, pendientes, pisos superpuestos y áreas restringidas.
- [x] Movimiento/paradas autoritativas, aproximación para interactuar, cancelación y coordenadas guardadas.
- [x] Transiciones entre ciudad, puerto, costa y océano en Atenas/Alejandría; indicadores y puertas nativos.
- [x] Diálogos/servicios de NPC, notificaciones legibles y orden de ventanas del Skill Tutor. Las órdenes de aprendizaje requieren un instructor cercano configurado y respetan su límite de enseñanza; las lecciones pagadas se conservan al reconectar.
- [x] Validación de servicios configurados por NPC para transferencias bancarias, almacén, adquisición de mascota, nobleza, creación de gremios, opciones de comercio y correo, y paneles de astillero/flota. Las operaciones vuelven a comprobar el alcance; se conservan los controles personales de mascota y correo.
- [x] Aprendizaje pago, experiencia/niveles, habilidades activas, recargas, efectos y paquetes de animación por arma.
- [x] Nivel y experiencia del personaje BBO en la interfaz original, aviso de subida de nivel y persistencia al reconectar. [Nivel del personaje en BBO](docs/bbo-client.md#character-level)
- [x] Misiones disponibles: requisitos, ofertas, diario, indicadores, progreso, entrega de objetos y recompensas únicas.
- [x] Guías introductorias terrestres/navales persistentes y prólogo implementado con diálogos nativos, incluida su omisión.
- [x] Guía nativa BBO con textos originales del cliente y progreso persistente. La carga del campo de prácticas compatible conserva los personajes existentes.
- [x] Grillas terrestres BBO con compresión RLE hasta 4096×4096, consultas espaciales de interacción y caché de rutas acotada, con cobertura de los recursos originales de ciudad y puerto de Atenas.
- [x] Seguimiento manual de tareas aceptadas en BBO mediante comandos nativos y restauración al reconectar o cambiar de escena.
- [x] Catálogo original de profesión e historia de BBO, elección inicial de profesión persistente y actualización de los primeros objetivos de profesión y tutor. [Alcance de las misiones](docs/bbo-profession-quests.md)
- [x] Visualización básica de mascotas, nombre, órdenes de seguir/esperar y persistencia.
- [x] Soporte de localización de textos del servidor y mensajes parciales en español.
- [x] Catálogo automático para investigar protocolo: paquetes/comandos/opciones de NPC desconocidos, manejadores marcados como incompletos, errores de procesamiento, eventos/RPC de servicio no manejados y fallos de RPC del gateway, con escritura asíncrona limitada y comando de consulta.

### Combate, recursos, inventario y economía

- [x] Selección de objetivos, aproximación/alcance, ataques continuos, daño/salud y animaciones terrestres.
- [x] Agresividad de monstruos, persecución, huida/regreso por rutas, muerte, reaparición, botín y experiencia.
- [x] Identidad de cada pieza de equipo, desgaste, estadísticas/modelos, intercambio y reparación paga seleccionada.
- [x] Bolsas, bodega, almacenes, uso dirigido de objetos y validación de capacidad.
- [x] Nodos de recursos, requisitos de habilidad/herramienta, recolección temporizada, agotamiento, visibilidad compartida, cancelación y reaparición.
- [x] Recolección, minería/fundición, tala/procesamiento, forja, fabricación y uso/equipamiento de los resultados de las recetas disponibles.
- [x] Recuperación de materiales/botín y ciclo de recolección/fabricación conservado al reconectar.
- [x] Comercios NPC, compra/venta, banco, límites de plata y requisitos/costes de nobleza.
- [x] Compra, venta y recompra desde las confirmaciones originales de BBO, con inventario y plata verificados al reconectar. La lista de recompra dura lo que dura la sesión del personaje. [Economía de BBO](docs/bbo-client.md#merchant-and-bank)
- [x] Depósitos, retiros y transferencias entre personajes desde la ventana bancaria original de BBO, con saldos verificados al reconectar. [Banco nativo](docs/native-bank.md#validation)
- [x] Intercambio consentido entre jugadores con transferencia atómica de objetos/dinero, capacidad y cancelación.
- [x] Puestos de venta/reparación conservando identidad y desgaste del equipo.
- [x] Cartas/paquetes, destinatarios conectados/desconectados, personajes alternativos, retiro en almacén y transferencias atómicas entre zonas.

### Barcos y servicios sociales

- [x] Barco inicial, compra/cambio, reconstrucción, pintura, reparación y servicios de tripulación.
- [x] Provisiones compradas en bodega, requisitos de salida, visualización y consumo durante el viaje.
- [x] Navegación, viajes puerto/costa/océano, desembarco y progresión naval guardada.
- [x] Arcos/alcances de baterías, munición, proyectiles diferidos, daño, recompensas únicas y estado de recuperación del barco.
- [x] Mapa de alta mar normal, posición del barco, zoom, niebla/exploración y descubrimiento guardado.
- [x] Presencia, chat local/privado/canales, amigos, bloqueos, grupos y transferencia social entre zonas.
- [x] Creación de gremios, solicitudes, cargos, contribuciones, departamentos, diplomacia y permisos de chat en el servidor.
- [x] Costes/membresía de gremios guardados atómicamente y recuperación de operaciones interrumpidas.

## Checklist pendiente para un servidor completo

### Contenido y compatibilidad con el cliente original

- [ ] Verificar el seguimiento manual general de tareas BBO en el cliente original e implementar el seguimiento automático cuando se confirmen sus reglas.
- [ ] Habilitar la aceptación y las recompensas de las misiones de profesión BBO tras verificar los requisitos originales, los NPC que las entregan, las definiciones de los objetos y la EXP de profesión de cada misión. [Requisitos pendientes de las misiones](docs/bbo-profession-quests.md#remaining-execution-requirements)
- [ ] Validar dentro del cliente original los cambios finales de la guía y el regreso al lugar de nacimiento, incluida la reconexión. Ya existe cobertura automática con SQLite.
- [ ] Completar las transiciones del tutorial BBO: este cliente no incluye el escenario de práctica en alta mar `1000002`; faltan las misiones de profesión y contenido posterior basados en datos originales. Ver [limitaciones BBO](docs/bbo-client.md).

- [ ] Poblar/validar todos los puertos, interiores, instancias, enlaces, NPC, monstruos, recursos, botines y servicios.
- [ ] Completar la introducción y el tutorial original por misiones. Las guías añadidas no reconstruyen todo el tutorial histórico.
- [ ] Completar cadenas de misiones, profesiones, habilidades, recetas, niveles de equipo, barcos y balance. Los contratos actuales contienen 8 misiones, 10 recetas y 2 definiciones de recursos.
- [ ] IA autónoma de NPC navales y separación/colisiones entre barcos verificadas con evidencia original.
- [ ] Sistemas navales adicionales al flujo de cañones disponible, incluidos equipo de ariete/gancho y sus acciones.
- [ ] Habilidades, combate y progresión de mascotas más allá de las órdenes básicas.
- [ ] Completar selección original de profesión y auditar indicadores/paneles de objetivo faltantes según la versión del cliente.
- [ ] Resolver las limitaciones del panel beta de administración de gremios y validar cada acción desde la interfaz.
- [ ] Corregir el fondo negro del mapa de alta mar del prólogo; el mapa del océano normal está disponible.
- [ ] Completar validación visual del hundimiento/recuperación y de las interfaces migradas pendientes.
- [ ] Completar localización de cliente/servidor: misiones, objetos, NPC, habilidades e interfaz.
- [ ] Implementar/validar sistemas comerciales faltantes: recompensas de exploración adicionales a la niebla del mapa, economía de rutas, reglas completas PvP/PK, asedios, eventos, subastas y contenido avanzado.
- [ ] Publicar un paquete reproducible de configuración/parches para los INI beta necesarios y la compatibilidad con Windows moderno.

### Servicio público y operación a gran escala

- [ ] Registro/recuperación de cuentas de autoservicio y mayor protección del login contra abuso e intentos reiterados.
- [ ] Conexiones internas autenticadas/cifradas, control de acceso de producción y protección de red.
- [ ] Ampliar validaciones contra trampas, límites de abuso/frecuencia y revisión de entradas malformadas/seguridad.
- [ ] Pruebas prolongadas entre varias máquinas con varios miles de usuarios, escenas densas, combate masivo terrestre/naval, comercio y fallos de almacenamiento.
- [ ] Filtrado de replicación por interés con comportamiento beta verificado; balanceo/instancias según la carga medida.
- [ ] Escalar más allá del escritor único SQLite, replicación/alta disponibilidad y restauración/recuperación de desastres probadas.
- [ ] Monitoreo/alertas, paneles operativos, procedimientos de actualización/rollback y automatización de versiones.

Referencia de emulador relacionada: [Mikael/vco-server-emulator](https://github.com/Mikael/vco-server-emulator). Este repositorio contiene código y definiciones de datos del servidor, no la instalación propietaria del juego.
