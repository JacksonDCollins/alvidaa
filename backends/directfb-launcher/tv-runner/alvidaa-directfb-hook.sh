# BEGIN ALVIDAA_DIRECTFB_LAUNCHER_V1
  echo "--- directfb native launcher ---"
  if [ -x /var/local/alvidaa/directfb/boot.sh ] && [ -f /var/local/alvidaa/directfb/enabled ] && [ ! -e /var/local/alvidaa/directfb/disabled ]; then
      /var/local/alvidaa/directfb/boot.sh </dev/null >/dev/null 2>&1 &
  fi
  # END ALVIDAA_DIRECTFB_LAUNCHER_V1
