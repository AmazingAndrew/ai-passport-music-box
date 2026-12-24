idf_component_register(
    SRCS "main.c"
         "mbox_app.c"
         "mbox_ui.c"
         "mbox_control.c"
         "mbox_motion.c"
         "mbox_player.c"
         "mbox_scene.c"
         "mbox_snow.c"
         "mbox_songs.c"
         "mbox_synth.c"
         "mbox_wake.c"
         "mbox_wind.c"
    INCLUDE_DIRS "."
    REQUIRES bsp esp_timer nvs_flash
)
