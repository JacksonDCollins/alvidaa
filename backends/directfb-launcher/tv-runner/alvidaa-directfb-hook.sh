# BEGIN ALVIDAA_DIRECTFB_LAUNCHER_V1
  echo "--- directfb native launcher ---"
  if [ -x /APPS/alvidaa/directfb/boot.sh ] && [ -f /APPS/alvidaa/directfb/enabled ] && [ ! -e /APPS/alvidaa/directfb/disabled ]; then
      /APPS/alvidaa/directfb/boot.sh </dev/null >/dev/null 2>&1 &
  fi
  # END ALVIDAA_DIRECTFB_LAUNCHER_V1
