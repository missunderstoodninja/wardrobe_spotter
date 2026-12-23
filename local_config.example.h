/* Copy to local_config.h (git-ignored) and fill in. Never commit the real key.
 * The key is compiled into the firmware, so anyone holding the board or the
 * built .bin can extract it: use a dedicated OpenRouter key with a low credit
 * limit. Wi-Fi is set up in Vibe Mode, not here. */
#pragma once
#define WARDROBE_API_KEY ""   /* OpenRouter API key */
#define WARDROBE_MODEL "anthropic/claude-haiku-5.5"
