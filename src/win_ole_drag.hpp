#pragma once

#include <string>

namespace ponpon {

// Starts a synchronous native Windows OLE outbound file drag (CF_HDROP, DROPEFFECT_COPY).
// Returns true if the drop succeeded onto a target (Desktop, Explorer, browser, etc.).
bool startNativeFileDrag(const std::wstring& filePath);

} // namespace ponpon
