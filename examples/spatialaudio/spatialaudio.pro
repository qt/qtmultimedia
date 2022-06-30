TEMPLATE = subdirs
qtHaveModule(widgets) {
    SUBDIRS += audiopanning
}
qtHaveModule(quick3d) {
    SUBDIRS += declarative-audioroom
}
