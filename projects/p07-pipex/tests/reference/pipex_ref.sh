#!/bin/bash
# make validate 専用: bash で同じ動作をする「正しいはずの実装」。テスト自体の誤りを見つけるため。
# pipex infile cmd1 ... cmdN outfile  →  < infile cmd1 | ... | cmdN > outfile
# pipex here_doc LIMITER cmd1 ... cmdN outfile  →  cmd1 << LIMITER | ... | cmdN >> outfile
if [ "$1" = here_doc ]; then
  lim=$2; shift 2
  out=${!#}; cmds=("${@:1:$#-1}")
  body=""
  while IFS= read -r line; do [ "$line" = "$lim" ] && break; body+="$line"$'\n'; done
  pipeline=$(printf '%s | ' "${cmds[@]}"); pipeline=${pipeline% | }
  printf '%s' "$body" | bash -c "$pipeline >> \"$out\""
else
  in=$1; shift
  out=${!#}; cmds=("${@:1:$#-1}")
  pipeline=$(printf '%s | ' "${cmds[@]}"); pipeline=${pipeline% | }
  bash -c "< \"$in\" $pipeline > \"$out\""
fi
