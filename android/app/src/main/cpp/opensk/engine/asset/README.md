# engine/asset + engine/world (owner D)

## Init (load time)
```c
osk_pak_mount("ux0:data/opensk/base.osk");         /* later mounts override earlier ones */
OskStreamConfig sc; osk_stream_default_config(&sc); osk_stream_init(&sc);   /* IO thread, core 1 */
OskResConfig rc; osk_res_default_config(&rc);
rc.gpu = osk_gfx_gpu_api();                        /* + rc.ext.* once gfx implements set_textures */
rc.budget[OSK_RES_MESH] = ...; rc.budget[OSK_RES_TEXTURE] = ...; rc.budget[OSK_RES_TERRAIN] = ...;
osk_res_init(&rc);
OskWorldConfig wc; osk_world_default_config(&wc); osk_world_init(&wc);
osk_world_open(osk_synth_key(OSK_ASSET_WORLD, tamriel_form_id, 0, 0));
```

## Per frame (main thread, this order)
```c
osk_stream_pump(1500);                 /* completion callbacks, time-budgeted (us) */
osk_res_update();                      /* dependency binding, eviction, issue reads */
osk_world_update(cam_pos, cam_vel);    /* grid streaming, prefetch, LOD selection */
list.count = 0;                        /* items from the frame allocator */
osk_world_build_draws(&view, &list);   /* visibility + sort keys; touches priorities */
osk_gfx_submit(&view, &list);          /* matrices in the list stay valid until next osk_world_update */
```

## Shutdown
`osk_world_shutdown(); osk_res_shutdown(); osk_stream_shutdown(); osk_pak_unmount_all();`

## Shim
`asset_shim.{h,c}` is the only platform/core dependency (log, time, alloc, heap, threads, files);
replace with engine/core + engine/platform by `s/oskshim_/osk_/` once those land.
Vita link needs: SceLibKernel_stub SceIofilemgr_stub SceKernelThreadMgr_stub SceProcessmgr_stub.
