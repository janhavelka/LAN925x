idf_build_get_property(lan925x_name LAN925X_COMPONENT)
idf_component_register(SRCS "main.cpp" PRIV_REQUIRES "${lan925x_name}")
