all: header_vs.inc header_fs.inc im2d_gl.inc im3d_gl.inc default_vs_gl.inc simple_fs_gl.inc matfx_gl.inc skin_gl.inc

header_vs.inc: header.vert
	(echo 'const char *header_vert_src =';\
	 tr -d '\r' <header.vert | sed 's/..*/"&\\n"/';\
	 echo ';') >header_vs.inc

header_fs.inc: header.frag
	(echo 'const char *header_frag_src =';\
	 tr -d '\r' <header.frag | sed 's/..*/"&\\n"/';\
	 echo ';') >header_fs.inc

im2d_gl.inc: im2d.vert
	(echo 'const char *im2d_vert_src =';\
	 tr -d '\r' <im2d.vert | sed 's/..*/"&\\n"/';\
	 echo ';') >im2d_gl.inc

im3d_gl.inc: im3d.vert
	(echo 'const char *im3d_vert_src =';\
	 tr -d '\r' <im3d.vert | sed 's/..*/"&\\n"/';\
	 echo ';') >im3d_gl.inc

default_vs_gl.inc: default.vert
	(echo 'const char *default_vert_src =';\
	 tr -d '\r' <default.vert | sed 's/..*/"&\\n"/';\
	 echo ';') >default_vs_gl.inc

simple_fs_gl.inc: simple.frag
	(echo 'const char *simple_frag_src =';\
	 tr -d '\r' <simple.frag | sed 's/..*/"&\\n"/';\
	 echo ';') >simple_fs_gl.inc

matfx_gl.inc: matfx_env.frag matfx_env.vert
	(echo 'const char *matfx_env_vert_src =';\
	 tr -d '\r' <matfx_env.vert | sed 's/..*/"&\\n"/';\
	 echo ';';\
	 echo 'const char *matfx_env_frag_src =';\
	 tr -d '\r' <matfx_env.frag | sed 's/..*/"&\\n"/';\
	 echo ';') >matfx_gl.inc

skin_gl.inc: skin.vert
	(echo 'const char *skin_vert_src =';\
	 tr -d '\r' <skin.vert | sed 's/..*/"&\\n"/';\
	 echo ';') >skin_gl.inc

