idf_component_register(
    SRCS
        "src/policy_format.c"
        "src/policy_builder.c"
        "src/ipv4_matcher.c"
        "src/domain_matcher.c"
        "src/firewall_eval.c"
        "src/dns_codec.c"
        "src/ip_pin_table.c"
        "src/ip_ptr_cache.c"
        "src/mdns_responder.c"
    INCLUDE_DIRS "include"
    REQUIRES core
)
