# The scaffold: `include/exchange/common/` and `src/exchange/common/`

Namespaces `exchange::`, `::rest::`, `::ws::`. An adapter never edits the scaffold.

- Two libraries. `exchange_common` is curl-free: the generic WS client, reconnection, `TickPrice`, the canonical enums and `read_toml_credentials`. `exchange_http` is the shared libcurl transport (`CurlHttpClient`, `HttpTimeouts`).
- `ix_ws_connection.hpp` is header-only, the one exception to "bodies in `src/`", so that no library links ixwebsocket; a caller of `IxWsConnection` links it.
- `TickPrice` (`tick_price.hpp`) makes the exact decimal text of a price or size: no floating-point formatting.
- `CurlHttpClient::perform` resets its handle first and sets every per-request option after the reset (the reset clears them). A non-GET request is written at most once: a pre-request callback (`CURLOPT_PREREQFUNCTION`) ends the call at a second write, and `perform` reads `CURLE_ABORTED_BY_CALLBACK` as that callback's doing, so another callback that can abort must be told apart from it. Never go back to `CURLOPT_FRESH_CONNECT` for it (over HTTP/2 libcurl still writes a refused request again, and every call pays a connect and a handshake), and never set the callback on a GET (it would end libcurl's recovery of a GET). Reasons: the comments in `http_client.cpp` and `http_client.hpp`.
