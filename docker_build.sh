#!/bin/bash
set -e

# Copy project sources into container root to avoid Windows bind-mount locking issues
echo "Copying files to container root..."
rm -rf /root/project
mkdir -p /root/project
cp -r /app/src /root/project/
if [ -d /app/resources ]; then
  cp -r /app/resources /root/project/
fi
if [ -d /app/scripts ]; then
  cp -r /app/scripts /root/project/
fi
if [ -d /app/node_modules ]; then
  cp -r /app/node_modules /root/project/
fi
cp /app/package.json /root/project/
cp /app/wscript /root/project/

cd /root/project

if [ -f /root/project/scripts/build_config_page.js ]; then
  echo "Bundling offline config page..."
  node /root/project/scripts/build_config_page.js
fi

echo "Installed Pebble SDK:"
pebble --version
pebble sdk list

echo "Building project..."
rm -rf build
pebble build

echo "Build succeeded! Copying final PBW, JS, and header files back to host..."
mkdir -p /app/build
cp /root/project/build/*.pbw /app/build/

if [ -f /root/project/build/project.pbw ]; then
  cp /root/project/build/project.pbw /app/build/app.pbw
else
  FIRST_PBW=$(find /root/project/build -maxdepth 1 -name '*.pbw' | head -n 1)
  if [ -n "$FIRST_PBW" ]; then
    cp "$FIRST_PBW" /app/build/app.pbw
  fi
fi

if [ -f /root/project/build/pebble-js-app.js ]; then
  cp /root/project/build/pebble-js-app.js /app/build/
fi
if [ -f /root/project/build/include/message_keys.auto.h ]; then
  cp /root/project/build/include/message_keys.auto.h /app/build/
fi
if [ -f /root/project/build/js/message_keys.json ]; then
  cp /root/project/build/js/message_keys.json /app/build/
fi

echo "Done! Compiled artifacts are in build/ (primary package: build/app.pbw)."
