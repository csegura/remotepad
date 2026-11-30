#include "gui/strings.h"

#include <windows.h>
#include <winnls.h>

#include <array>
#include <cstddef>

namespace ui {
namespace {

struct Entry {
    const wchar_t* en;
    const wchar_t* es;
};

// Order must match the Str enum.
constexpr std::array<Entry, static_cast<size_t>(Str::ErrTimeout) + 1> kTable{{
    {L"Destination", L"Destino"},
    {L"Preview", L"Vista previa"},
    {L"Session", L"Sesión"},
    {L"Port", L"Puerto"},
    {L"Access from the tablet", L"Acceso desde la tablet"},
    {L"URL for the tablet", L"URL para la tablet"},
    {L"Scan the code with the tablet to open the drawing.",
     L"Escanea el código con la tablet para abrir el dibujo."},
    {L"CTRL+SHIFT+, clears the drawings\r\nCTRL+SHIFT+Q ends the session",
     L"CTRL+SHIFT+, borra los dibujos\r\nCTRL+SHIFT+Q termina la sesión"},
    {L"Refresh", L"Actualizar"},
    {L"Pick by click", L"Elegir con clic"},
    {L"Start", L"Iniciar"},
    {L"Stop", L"Detener"},
    {L"Copy", L"Copiar"},
    {L"LAN", L"LAN"},
    {L"Internet", L"Internet"},
    {L"Clear drawings", L"Borrar dibujos"},
    {L"All", L"Todos"},
    {L"Full screen", L"Pantalla completa"},
    {L"primary", L"principal"},
    {L"Draw over your windows or monitors from a tablet or phone",
     L"Dibuja sobre tus ventanas o monitores desde una tablet o un móvil"},
    {L"Select a window or monitor in the list, or use \"Pick by click\".",
     L"Selecciona una ventana o un monitor en la lista, o usa \"Elegir con clic\"."},
    {L"The port must be a number between 1 and 65535.",
     L"El puerto debe ser un número entre 1 y 65535."},
    {L"Click the target window (ESC cancels)...",
     L"Haz clic sobre la ventana destino (ESC cancela)..."},
    {L"Selection cancelled.", L"Selección cancelada."},
    {L"Window selected.", L"Ventana seleccionada."},
    {L"Stopped", L"Detenido"},
    {L"Running on port {0}", L"En ejecución en el puerto {0}"},
    {L"Session ended.", L"Sesión finalizada."},
    {L"Select a window or monitor to see its preview.",
     L"Selecciona una ventana o un monitor para ver la vista previa."},
    {L"The window is minimized.", L"La ventana está minimizada."},
    {L"Available when the session starts.", L"Disponible al iniciar la sesión."},
    {L"RemotePad - running", L"RemotePad - en ejecución"},
    {L"RemotePad - stopped", L"RemotePad - detenido"},
    {L"Show", L"Mostrar"},
    {L"Stop session", L"Detener sesión"},
    {L"Exit", L"Salir"},
    {L"Could not create the RemotePad window.", L"No se pudo crear la ventana de RemotePad."},
    {L"The session is already running.", L"La sesión ya está en ejecución."},
    {L"The target window no longer exists.", L"La ventana destino ya no existe."},
    {L"Could not initialize the overlay on the selected window.",
     L"No se pudo inicializar el overlay sobre la ventana seleccionada."},
    {L"Could not open port {0}. It may be in use.", L"No se pudo abrir el puerto {0}. Puede estar en uso."},
    {L"The server took too long to start.", L"El servidor tardó demasiado en iniciarse."},
}};

bool gSpanish = false;

} // namespace

void initLanguage() {
    gSpanish = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
}

bool isSpanish() {
    return gSpanish;
}

const wchar_t* text(Str id) {
    const Entry& entry = kTable[static_cast<size_t>(id)];
    return gSpanish ? entry.es : entry.en;
}

std::wstring format(Str id, int value) {
    std::wstring result = text(id);
    const std::wstring token = L"{0}";
    const size_t pos = result.find(token);
    if (pos != std::wstring::npos) {
        result.replace(pos, token.size(), std::to_wstring(value));
    }
    return result;
}

} // namespace ui
