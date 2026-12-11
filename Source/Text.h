#pragma once

#include <juce_core/juce_core.h>

// juce::String ("...") lê o texto como ASCII/Latin-1: acentos viram lixo. Todo texto com
// acento passa por aqui (o projeto compila com /utf-8, então os literais estão em UTF-8).
#define U8(literal) juce::String (juce::CharPointer_UTF8 (literal))
