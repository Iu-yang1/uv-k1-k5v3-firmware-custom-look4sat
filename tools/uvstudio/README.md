# UV Studio L4S adapter

Upstream source: armel/armel.github.io, commit 5ef48d550c0b805cad6db007471ee61de091f866, directory uvstudio (Apache-2.0; preserve upstream LICENSE and NOTICE).

Run:
    git clone https://github.com/armel/armel.github.io.git upstream-site
    git -C upstream-site checkout 5ef48d550c0b805cad6db007471ee61de091f866
    python3 tools/uvstudio/patch_uvstudio.py upstream-site/uvstudio
    node tools/uvstudio/test_capacity.mjs upstream-site/uvstudio/js/flash.js
    python3 -m http.server --directory upstream-site/uvstudio 8000

Open http://localhost:8000/ in a Web Serial-capable browser. CI produces the adapted full studio as uvstudio-l4s. No modification to upstream's site or firmware catalog is performed.

Physical app count is discovered via INFO (0x0730/0x0731) using APP_ERR_SLOT as the boundary. Empty slots are valid. The 16/48/64/81/84/100-slot formats keep their existing addresses and wire commands. The adaptation does not implement any extended app image format yet. The original upstream user interface and erase/write/read flows are retained. Asset capacity is discovered from the running firmware (16/20/24 KiB); do not use an old firmware's slot inventory to write into the retired region. Hardware connection remains to be verified.
