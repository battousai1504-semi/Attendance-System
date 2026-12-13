idf_component_register(
    SRCS
        "src/api.c"
        "src/captive_dns.c"
        "src/captive_dns_reply.c"
        "src/connect_job.c"
        "src/portal.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "src"
    EMBED_TXTFILES "www/setup.html"
    REQUIRES setup storage
    PRIV_REQUIRES audio esp_http_server lwip net platform
)
