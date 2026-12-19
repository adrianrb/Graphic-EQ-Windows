// Enumeração e escolha dos endpoints WASAPI usados pelo equalizador.
#pragma once
#include <string>
#include <vector>

namespace audio {

struct DeviceInfo {
    std::wstring id;    // endpoint ID (persistido no .ini)
    std::wstring name;  // nome amigável exibido na interface
};

// Lista endpoints ativos. Requer COM inicializado na thread chamadora.
std::vector<DeviceInfo> ListDevices(bool capture, std::wstring* error);

// Nome amigável de um endpoint; vazio se ele não existir/estiver inativo.
std::wstring DeviceName(const std::wstring& id, bool capture,
                        std::wstring* error);

// ID do endpoint de reprodução padrão (eRender/eConsole).
std::wstring DefaultRenderId(std::wstring* error);

// Heurística para não escolher o próprio cabo virtual como saída real.
bool LooksLikeVirtual(const std::wstring& name);

// Escolhas automáticas: entrada prefere "CABLE Output"; saída prefere o padrão
// que não seja virtual e, na falta dele, o primeiro dispositivo físico.
std::wstring AutoSelectCapture(const std::vector<DeviceInfo>& devices);
std::wstring AutoSelectRender(const std::vector<DeviceInfo>& devices);

}  // namespace audio
