#pragma once

#include "common/config.h"

#include <string>
#include <vector>

namespace mirino {

// Bitmap in formato BGRA premultiplied (stesso layout di D3D/DirectComposition).
struct Bitmap {
    int width = 0;
    int height = 0;
    std::vector<uint32_t> pixels;

    bool Empty() const { return width <= 0 || height <= 0 || pixels.empty(); }
    void Reset(int w, int h);
};

// Genera il mirino da disegnare.
// targetHeight = altezza in pixel della superficie di destinazione (monitor o backbuffer).
// Per il codice applica scala/risoluzione; per le immagini ridimensiona l'immagine.
Bitmap RenderOverlay(const CrosshairConfig& config, int targetHeight);

// Carica un'immagine (PNG/JPG/BMP/GIF/TIFF) e la restituisce premultiplied, dimensioni native.
Bitmap LoadImageFile(const std::wstring& path);

// Compone un mirino immagine gia' decodificato (usato per evitare di rileggere il file).
Bitmap RenderImageOverlay(const Bitmap& image, const CrosshairConfig& config, int targetHeight);

// Ridimensionamento bilineare su dati premultiplied.
Bitmap ScaleBitmap(const Bitmap& source, int width, int height);

}  // namespace mirino
