requires(!winrt:!watchos:!android:qtHaveModule(websockets):qtHaveModule(gui):qtConfig(opengl))

# Include the tests in the default build target. QT_BUILD_PARTS is normally
# set by Qt's configure script (super builds only); without it, qt_parts
# marks the tests as no_default_target, and builds of the default target
# (what IDEs like Qt Creator run) never build them.
!contains(QT_BUILD_PARTS, tests): QT_BUILD_PARTS += tests

load(qt_parts)
