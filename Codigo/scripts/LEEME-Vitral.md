# Vitral local

Extrae todo y abre Abrir-Vitral.bat o App/Vitral.exe. Mantén los archivos de App juntos. Esta copia de desarrollo está sin firmar. El código fuente y las instrucciones de compilación están en Codigo/README.md. Las dependencias de compilación se preparan por separado. Incluye el código del proyecto, sin la caché de compilación ni el historial Git.

En el editor, importa una imagen o crea un lienzo y selecciona una capa de píxeles. Abre Funciones junto a las flechas de deshacer y rehacer. Invertir aplica el cambio directamente. Reemplazar color abre una vista previa. Los comandos deshabilitados dependen de la capa activa. Busca más opciones en Objetos inteligentes, en el panel de capas y en Buscar todos los comandos.

## MCP local opcional

1. Usa Node.js 22 o posterior. El editor funciona también sin Node.
2. En Vitral activa Funciones → Permitir MCP local. Desmárcalo para desconectar. Se inicia apagado en cada sesión. Usa una sola ventana de Vitral para MCP.
3. Para clientes con servidores MCP por stdio, integra la entrada vitral de mcp.json en la configuración del cliente, conservando sus otros servidores. Si mueves la carpeta, actualiza la ruta absoluta a Codigo/mcp/vitral.mjs y la de node.exe. El cliente inicia el servidor. No necesita puerto ni URL.
4. Pide a la IA que use vitral_listar. Luego prueba vitral_solicitar con el argumento {"id":"adjust.replace_color"}. Revisa el documento activo y confirma o rechaza la solicitud en Vitral. Abrir un diálogo no confirma su resultado.

La conexión permite a procesos del mismo usuario local consultar los comandos y su disponibilidad. No envía el lienzo, rutas ni imágenes. El cliente de IA puede enviar la conversación y los resultados a su proveedor. No hay acceso a archivos, ejecución de terminal ni edición autónoma mediante estas herramientas.
