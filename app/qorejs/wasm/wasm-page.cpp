#include "wasm-page.h"

#include <emscripten/val.h>

void WasmPage::notify(const QString& event, const QString& detail)
{
    emscripten::val f = emscripten::val::global("__qoreOnHostEvent");
    if (f.typeOf().as<std::string>() != "function") return;
    f(event.toStdString(), detail.toStdString());
}
