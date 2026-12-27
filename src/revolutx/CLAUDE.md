# Revolut X: `include/exchange/revolutx/` and `src/revolutx/`

Namespace `exchange::revolutx` (`::rest::`, `::ws::`), behind `CRYPTOCOGS_BUILD_REVOLUTX`. Links `exchange_common`, `exchange_http` and OpenSSL (PUBLIC: `auth.hpp` declares signing helpers), and no other venue. Read the comment at the top of a header (`auth.hpp`, `rest_api.hpp`, `ws*.hpp`) before editing it: wire formats, signing and quirks are there.

- Signs with Ed25519. The WS is market data only (`ws.hpp`).
