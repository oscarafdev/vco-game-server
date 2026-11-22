# Localización incremental

`config/emulator.json` selecciona `Language` (`es` en VCOnline local). Los catálogos JSON usan claves estables y argumentos `{0}`, `{1}`, etc. Los textos sin traducción conservan su frase original en inglés. El catálogo se carga al iniciar el servidor.

Primera etapa: avisos de salud/energía, requisitos de equipo, subida de nivel y algunos mensajes del instructor y habilidades especiales. Los nombres internos `SKILL_*`, `US_*` e identificadores de objetos permanecen intactos porque el cliente los utiliza para imágenes y reglas.

El protocolo de esta beta usa Latin-1, compatible con los acentos del español; no enviar UTF-8 directamente. Los mensajes mantienen sus espacios y la misma frase se ve en el chat. El cartel vacío era un borrado tardío del cliente, corregido por `Client/scripts/Apply-Compatibility.ps1`; el parser admite tanto espacios normales como 0x03.

La interfaz, nombres de habilidades, objetos, misiones y textos de recursos del cliente siguen en inglés. Su traducción es una etapa posterior, con copias originales y pruebas sobre los recursos que el cliente realmente carga.

Ejecutar `scripts/Test-Gameplay.ps1` para revisar persistencia de habilidades iniciales, requisitos del equipo, formato de experiencia y textos del protocolo.
