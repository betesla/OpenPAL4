# Combat SDL input reuse

Combat End closes the installed input provider and restores the saved render
callback. The application survives a return to Scene, so the next encounter
must retire the closed provider, hover and target owners before building new
ones. Reinstallation checks that the real pointer hook and hover target are
uninstalled and that the saved render callback was restored.

The HOST physical-start fixture exercises installation, real pointer dispatch,
provider close and callback restoration, then a second installation and real
dispatch before the normal Combat End cleanup. The 5702 original Magic fixture
passed on the surfaceless SDL/EGL host; this does not establish a complete
second encounter or Switch hardware behavior.
