#!/bin/bash
# Publica uma versão do SmallTV Pomodoro na ordem certa, conferindo cada passo:
#   scripts/publicar.sh [--beta] [--publicar]
#   scripts/publicar.sh --promover <versão> [--publicar]
#
# Sem --publicar é um ensaio: confere, compila, testa e monta o site numa pasta temporária, mostrando o que
# mudaria, sem enviar nada. Com --publicar: envia o site (gh-pages), cria o release e confere no ar.
#   estável (padrão): o commit já precisa estar no origin/main; atualiza firmware/latest.json (todos recebem).
#   --beta: versão de teste; vai para firmware/beta/ e firmware/beta.json (só quem marcou "Receber versões
#           de teste" no painel) e o release sai como pré-lançamento.
#   --promover <versão>: a versão de teste <versão> (release v<versão>, pré-lançamento) vira estável SEM recompilar:
#           os arquivos dela em firmware/beta[/l2]/ do site são conferidos contra o release e copiados byte a byte
#           para firmware[/l2]/, e o latest.json sai do scripts/ponte.cjs (via scripts/promover.cjs). Ver promover().
# Notas (3 itens curtos por idioma): notas/<versão>.json = {"pt": [...], "en": [...], "es": [...]}
# Requer: git, gh (logado), node, arduino-cli; testes em C++ no Linux ou no WSL (g++ com multilib).
set -euo pipefail
cd "$(dirname "$0")/.."
BETA=0
PUB=0
PROMOVER=
USO="uso: $0 [--beta] [--publicar]  |  $0 --promover <versão> [--publicar]"
while [ $# -gt 0 ]; do
  case "$1" in
    --beta) BETA=1 ;;
    --publicar) PUB=1 ;;
    --promover) [ $# -ge 2 ] && [[ "$2" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "$USO"; exit 2; }; PROMOVER=$2; shift ;;
    *) echo "$USO"; exit 2 ;;
  esac
  shift
done
[ -z "$PROMOVER" ] || [ $BETA = 0 ] || { echo "--promover não combina com --beta"; exit 2; }
REPO=davicorrea0/smalltv-pomodoro
SITE=https://davicorrea0.github.io/smalltv-pomodoro
say() { printf '\n== %s\n' "$*"; }
die() { echo "ERRO: $*" >&2; exit 1; }

# Procura segredos no que mudou do último release estável até o commit $1 (o que vai ser publicado).
segredos() {
  say "segredos no que mudou desde o último release estável"
  local LAST
  LAST=$(gh release list -R "$REPO" -L 20 --exclude-pre-releases --json tagName -q '.[0].tagName')
  [ -n "$LAST" ] || die "último release estável não encontrado em $REPO para conferir segredos no diff"
  if git diff --unified=0 "$LAST" "$1" -- . ':!*.bin' ':!*.gz' | grep '^+' | grep -v '^+++' | grep -inE 'password\s*[:=]|api[_-]?key\s*[:=]|secret\s*[:=]|token\s*[:=]|BEGIN [A-Z ]*PRIVATE KEY|Bearer [A-Za-z0-9_-]{20,}' |
    grep -vE 'password=(true|false)|allowed=password|formToken = token|\.token\b|\*\*Optional panel password:\*\*|: !secret [a-z_]+$'; then  # !secret: referência ao secrets.yaml do HA, sem valor
    die "possível segredo no diff (linhas acima): confira antes de publicar"
  fi
  echo "nada encontrado (de $LAST até $(git rev-parse --short "$1"))"
}

# Corpo do release: notas_release <arquivo de notas> <cabe 0|1> <ponte>. O mesmo modelo na publicação e no --promover.
notas_release() {
  node -e 'const n=JSON.parse(require("fs").readFileSync(process.argv[3],"utf8"));console.log(n.pt.map(x=>"- "+x).join("\n")+"\n\n## Como instalar\nPelo painel: \"Atualizar agora\". Pelo `/update`: envie o **`.bin.gz` sem descompactar** junto com o **`.bin.gz.sig`** (a assinatura; sem ela o relógio recusa). Confira os arquivos com `SHA256SUMS.txt`."+(process.argv[1]=="1"?"":"\n\nEsta versão não cabe no layout antigo da flash: relógios na 1.23.x ou anterior (e quem ainda não passou pela "+process.argv[2]+") instalam antes a **"+process.argv[2]+"**, que o painel oferece sozinho; pelo `/update` ou pelo modo de recuperação, use o `.bin.gz` da "+process.argv[2]+". Um arquivo grande demais é recusado sem risco."))' "$2" "$3" "$1"
}

# Cópia do gh-pages numa pasta temporária (worktree destacado), apagada na saída do script. Define W.
site_temp() {
  W=$(mktemp -d)/gh-pages
  git -c core.autocrlf=false worktree add -q --detach "$W" origin/gh-pages
  trap 'git worktree remove --force "$W" 2>/dev/null || true' EXIT
}

# --promover <versão>: a versão de teste vira estável com os MESMOS arquivos do beta (recompilar mudaria o .gz).
# Ensaio (sem --publicar): confere tudo, monta o site numa pasta temporária e mostra o diff do latest.json e a lista
# de arquivos. Com --publicar: envia o site, marca o release como estável (Latest) e confere no ar.
# Travas do --publicar: 48 h desde a publicação do beta e, para uma versão que só vai pelo l2 (não cabe na janela
# antiga), S2_L2_TESTADOS=sim (migração 1.23.x → ponte → 4M2M e uma instalação pelo l2 testadas num relógio).
promover() {
  local VER=$PROMOVER TAG=v$PROMOVER T
  T=$(mktemp -d)
  say "promover a $VER (teste) a estável$([ $PUB = 1 ] && echo ', PUBLICANDO' || echo ', ensaio: nada será enviado')"
  [ -z "$(git status --porcelain --untracked-files=no)" ] || die "há mudanças não commitadas"
  git fetch -q origin

  say "release $TAG"
  gh release view "$TAG" -R "$REPO" --json isPrerelease,publishedAt,targetCommitish,assets,body > "$T/release.json" 2>/dev/null ||
    die "o release $TAG não existe (publique antes a versão de teste com --beta --publicar)"
  local PRE TARGET HORAS
  read -r PRE TARGET HORAS < <(node -e 'const r=require(process.argv[1]);console.log(r.isPrerelease,r.targetCommitish,Math.floor((Date.now()-Date.parse(r.publishedAt))/36e5))' "$T/release.json")
  [ "$PRE" = true ] || die "o release $TAG já não é pré-lançamento (já foi promovido?)"
  git cat-file -e "$TARGET^{commit}" 2>/dev/null || die "o commit do release ($TARGET) não está neste clone"
  git merge-base --is-ancestor "$TARGET" origin/main || git merge-base --is-ancestor "$TARGET" origin/release/ponte 2>/dev/null ||
    die "o commit do release ($TARGET) não está no origin/main nem no origin/release/ponte"
  echo "pré-lançamento do commit $(git rev-parse --short "$TARGET"), publicado há $HORAS h"
  local TRAVAS=()
  [ "$HORAS" -ge 48 ] || TRAVAS+=("o beta tem só $HORAS h no ar (mínimo 48 h)")

  segredos "$TARGET"

  say "notas (fonte única: notas/$VER.json do origin/main, para o latest.json, o release e a página Versões)"
  git show "origin/main:notas/$VER.json" > "$T/notas.json" 2>/dev/null || die "faltam as notas no origin/main: notas/$VER.json"
  # a página Versões (releases-page.cjs) lê as notas desta cópia: tem que ser o mesmo texto do main
  cmp -s "$T/notas.json" "notas/$VER.json" || die "notas/$VER.json daqui é diferente do origin/main (atualize com git pull)"
  echo "notas/$VER.json do origin/main (último commit nelas: $(git log -1 --format=%h origin/main -- "notas/$VER.json"))"

  say "site (gh-pages)"
  site_temp
  local PB PE CABE PONTE_EST
  read -r PB PE CABE PONTE_EST < <(node -e '
const fs=require("fs"),[w,ver,data,out,nf]=process.argv.slice(1),ler=f=>JSON.parse(fs.readFileSync(w+"/firmware/"+f,"utf8"));
const latest=ler("latest.json"),beta=ler("beta.json"),notas=JSON.parse(fs.readFileSync(nf,"utf8"));
const r=require("./scripts/promover.cjs").montarLatest({latest,beta,versao:ver,data,notas});
fs.writeFileSync(out,JSON.stringify(r.json,null,2)+"\n");fs.writeFileSync(out+".erros",r.errosNotas.map(e=>e+"\n").join(""));
console.log(r.prefixoBeta,r.prefixoEstavel||"-",r.cabe?1:0,r.ponteEstavel)' "$W" "$VER" "$(date +%F)" "$T/latest.json" "$T/notas.json") ||
    die "não consegui montar o latest.json (veja acima)"
  while IFS= read -r l; do TRAVAS+=("notas/$VER.json: $l"); done < "$T/latest.json.erros"
  [ "$PE" = - ] && PE=
  local SRC=firmware/${PB%/} DST=firmware${PE:+/${PE%/}}
  if [ "$CABE" = 1 ]; then
    echo "cabe na janela de 1 MB do layout antigo: vira o topo do latest.json (ponte), em $DST/"
  else
    echo "não cabe na janela de 1 MB do layout antigo: vai para o l2 do latest.json (só relógios 4M2M), em $DST/; o topo continua a ponte $PONTE_EST"
    [ "${S2_L2_TESTADOS:-}" = sim ] || TRAVAS+=("estável maior que a janela antiga: falta S2_L2_TESTADOS=sim (testar num relógio a ponte 1.23.x → $PONTE_EST → 4M2M e uma instalação pelo l2)")
  fi

  say "arquivos do beta ($SRC/) contra o release $TAG"
  local f a
  for f in smalltv-pomodoro.bin smalltv-pomodoro.bin.gz smalltv-pomodoro.bin.sig smalltv-pomodoro.bin.gz.sig; do
    a=${f/smalltv-pomodoro/smalltv-pomodoro-$TAG}
    [ -f "$W/$SRC/$f" ] || die "falta $SRC/$f no site"
    node -e 'const fs=require("fs"),c=require("crypto"),[rel,a,f]=process.argv.slice(1),x=require(rel).assets.find(x=>x.name==a);
if(!x)throw new Error("o release não tem "+a);const b=fs.readFileSync(f),h="sha256:"+c.createHash("sha256").update(b).digest("hex");
if(b.length!==x.size||h!==x.digest)throw new Error(a+": o arquivo do site ("+b.length+" B, "+h.slice(7,15)+"…) é diferente do release ("+x.size+" B, "+String(x.digest).slice(7,15)+"…)");
console.log(f.split("/").pop()+": "+b.length+" B, sha256 "+h.slice(7,23)+"… = release")' "$T/release.json" "$a" "$W/$SRC/$f" || die "o beta no site não é o do release $TAG"
  done
  # a entrada do JSON tem que descrever esses arquivos (tamanhos e assinaturas)
  node -e 'const fs=require("fs"),[j,d,ver]=process.argv.slice(1),e=JSON.parse(fs.readFileSync(j,"utf8")),v=[e,e.l2].find(x=>x&&x.version==ver);
const b=n=>fs.readFileSync(d+"/smalltv-pomodoro."+n);
if(v.size!==b("bin").length||v.gzsize!==b("bin.gz").length||v.sig!==b("bin.sig").toString("base64")||v.gzsig!==b("bin.gz.sig").toString("base64"))throw new Error("a entrada do JSON não confere com os arquivos (tamanho ou assinatura)")' "$T/latest.json" "$W/$SRC" "$VER" ||
    die "o beta.json não descreve os arquivos de $SRC/"
  node scripts/conferir-gz.cjs "$W/$SRC/smalltv-pomodoro.bin" "$W/$SRC/smalltv-pomodoro.bin.gz" || die "o .bin.gz não é seguro para o eboot (veja acima)"
  node scripts/assinar.cjs verify "$W/$SRC/smalltv-pomodoro.bin" "$W/$SRC/smalltv-pomodoro.bin.gz"
  local P
  P=$(node -p 'const j=require(process.argv[1]);[j,j.l2].find(x=>x&&x.version==process.argv[2]).panel' "$T/latest.json" "$VER")
  [ -f "$W/panel/$P" ] || die "o painel $P não está no site"
  echo "painel $P no site"

  say "cópia byte a byte $SRC/ → $DST/"
  mkdir -p "$W/$DST"
  for f in smalltv-pomodoro.bin smalltv-pomodoro.bin.gz smalltv-pomodoro.bin.sig smalltv-pomodoro.bin.gz.sig; do
    cp "$W/$SRC/$f" "$W/$DST/$f"
    cmp -s "$W/$SRC/$f" "$W/$DST/$f" || die "a cópia de $f não ficou idêntica"
  done
  echo "4 arquivos copiados e conferidos com cmp"

  say "firmware/latest.json (diff)"
  cp "$T/latest.json" "$W/firmware/latest.json"
  git -c core.autocrlf=false -C "$W" --no-pager diff -- firmware/latest.json
  node -e 'const j=require(process.argv[1]),s=x=>JSON.stringify({version:x.version,size:x.size,gzsize:x.gzsize,file:x.file,gz:x.gz,panel:x.panel});
console.log("firmware/latest.json:",s(j),j.ponte?"(ponte)":"");if(j.l2)console.log("  l2 (só relógios 4M2M):",s(j.l2))' "$W/firmware/latest.json"
  # o beta.json não muda e continua válido (os arquivos para os quais ele aponta existem)
  git -c core.autocrlf=false -C "$W" diff --quiet -- firmware/beta.json || die "o beta.json mudou"
  node -e 'const fs=require("fs"),w=process.argv[1],j=JSON.parse(fs.readFileSync(w+"/firmware/beta.json","utf8"));
for(const e of [j,j.l2].filter(Boolean))for(const k of ["file","gz"])if(!fs.existsSync(w+"/firmware/"+e[k]))throw new Error("o beta.json aponta para "+e[k]+", que não existe");
console.log("firmware/beta.json: sem mudança e válido ("+j.version+(j.l2?", l2 "+j.l2.version:"")+")")' "$W" || die "o beta.json do site não é válido"
  node scripts/noticias-page.cjs "$W" > /dev/null || die "não consegui gerar a página de novidades"
  node scripts/site-seo.cjs "$W"
  git -c core.autocrlf=false -C "$W" add -A
  say "arquivos que mudam no site"
  git -c core.autocrlf=false -C "$W" status --short
  mkdir -p build/promover && cp "$W/firmware/latest.json" "build/promover/latest-$VER.json"
  echo "cópia do latest.json novo: build/promover/latest-$VER.json"

  say "corpo do release $TAG que será gravado"
  notas_release "$T/notas.json" "$CABE" "$PONTE_EST" | tee "$T/notas.md"

  if [ ${#TRAVAS[@]} -gt 0 ]; then
    say "travas do --publicar"
    printf ' - %s\n' "${TRAVAS[@]}"
  fi
  if [ $PUB = 0 ]; then
    say "ensaio concluído: nada foi enviado (para publicar: $([ "$CABE" = 1 ] || echo 'S2_L2_TESTADOS=sim ')$0 --promover $VER --publicar)"
    return 0
  fi
  [ ${#TRAVAS[@]} = 0 ] || die "publicação recusada pelas travas acima"

  say "enviando o site"
  git -C "$W" commit -q -m "Promove firmware $VER a estável"
  git -C "$W" push -q origin HEAD:gh-pages
  local SITE_COMMIT ANTERIOR
  SITE_COMMIT=$(git -C "$W" rev-parse --short HEAD)
  ANTERIOR=$(gh api "repos/$REPO/releases/latest" -q .tag_name 2>/dev/null || echo '<release estável anterior>')
  mkdir -p build/promover && cp "$T/notas.md" "build/promover/notas-release-$VER.md"
  echo "site enviado (gh-pages $SITE_COMMIT). Para desfazer a promoção, se preciso:"
  echo "  git fetch origin gh-pages; git worktree add --detach <pasta> origin/gh-pages; git -C <pasta> revert --no-edit $SITE_COMMIT; git -C <pasta> push origin HEAD:gh-pages"
  echo "  gh release edit $TAG -R $REPO --prerelease; gh release edit $ANTERIOR -R $REPO --latest"

  say "release $TAG: estável e Latest"
  gh release edit "$TAG" -R "$REPO" --prerelease=false --latest --notes-file "$T/notas.md" >/dev/null ||
    die "o site já foi enviado, mas o release não mudou. Termine à mão: gh release edit $TAG -R $REPO --prerelease=false --latest --notes-file build/promover/notas-release-$VER.md; depois node scripts/releases-page.cjs numa cópia do gh-pages e publique o site"

  say "página de versões"
  if node scripts/releases-page.cjs "$W" > /dev/null; then
    git -c core.autocrlf=false -C "$W" add -A
    git -C "$W" diff --cached --quiet || { git -C "$W" commit -q -m "Site: $VER estável em Versões" && git -C "$W" push -q origin HEAD:gh-pages; }
  else
    echo "aviso: não consegui gerar a página de versões; refaça com node scripts/releases-page.cjs <cópia do gh-pages>" >&2
  fi

  say "conferindo no ar"
  local v="" GZSHA
  for i in $(seq 1 40); do
    v=$(curl -s "$SITE/firmware/latest.json?x=$RANDOM" | node -e 'let s="";process.stdin.on("data",d=>s+=d).on("end",()=>{try{const j=JSON.parse(s),e=process.argv[1]=="1"?j:(j.l2||{});console.log(e.version+" "+e.gz)}catch(e){}})' "$CABE")
    [ "$v" = "$VER ${PE}smalltv-pomodoro.bin.gz" ] && break
    sleep 15
  done
  [ "$v" = "$VER ${PE}smalltv-pomodoro.bin.gz" ] || die "o latest.json no ar não mostra $VER em ${PE}smalltv-pomodoro.bin.gz (mostra: $v)"
  echo "latest.json no ar: $v"
  GZSHA=$(node -p 'require(process.argv[1]).assets.find(x=>x.name==process.argv[2]).digest.slice(7)' "$T/release.json" "smalltv-pomodoro-$TAG.bin.gz")
  [ "$(curl -s "$SITE/$DST/smalltv-pomodoro.bin.gz?x=$RANDOM" | sha256sum | cut -c1-64)" = "$GZSHA" ] || die "o .bin.gz servido em $DST/ é diferente do release"
  echo ".bin.gz servido em $DST/: sha256 ${GZSHA:0:16}… = release"
  [ "$(gh api "repos/$REPO/releases/latest" -q .tag_name)" = "$TAG" ] || die "o release Latest no GitHub não é $TAG"
  [ "$(gh release view "$TAG" -R "$REPO" --json isPrerelease -q .isPrerelease)" = false ] || die "o release $TAG ainda é pré-lançamento"
  echo "release $TAG: estável e Latest"
  say "promovida: $VER (estável) — $SITE/firmware/latest.json"
}
[ -z "$PROMOVER" ] || { promover; exit 0; }
VER=$(grep -m1 -o 'FW_VERSION "[^"]*"' smalltv-pomodoro/app.h | cut -d'"' -f2)
TAG="v$VER"
NOTAS="notas/$VER.json"
if [ $BETA = 1 ]; then KIND="teste (beta)"; DIR=firmware/beta; JSON=firmware/beta.json; else KIND=estável; DIR=firmware; JSON=firmware/latest.json; fi

say "versão $VER, $KIND$([ $PUB = 1 ] && echo ', PUBLICANDO' || echo ', ensaio: nada será enviado')"
[ -z "$(git status --porcelain --untracked-files=no)" ] || die "há mudanças não commitadas"
git fetch -q origin
gh release view "$TAG" -R "$REPO" >/dev/null 2>&1 && die "o release $TAG já existe"
# Estável sai do main (1.27+) ou do release/ponte (1.26.x, a versão que leva os relógios do layout antigo ao 4M2M).
PONTE_RAMO=0
if [ "$(git rev-parse HEAD)" = "$(git rev-parse -q --verify origin/release/ponte 2>/dev/null)" ]; then PONTE_RAMO=1; fi
if [ $BETA = 0 ] && [ "$(git rev-parse HEAD)" != "$(git rev-parse origin/main)" ] && [ $PONTE_RAMO = 0 ]; then
  die "versão estável: o commit atual precisa já estar no origin/main ou no origin/release/ponte"
fi
[ -f "$NOTAS" ] || die "faltam as notas da versão: $NOTAS"
node -e 'const n=require("./'"$NOTAS"'");for(const l of ["pt","en","es"])if(!Array.isArray(n[l])||!n[l].length)throw new Error("notas sem "+l)'

segredos HEAD

say "simulador e painel"
[ -d web/node_modules ] || (cd web && npm install --no-audit --no-fund)
bash sim/build.sh | grep -E "troca|^pomodoro|painel:|ponte:|promover:"
git checkout -q -- faces/ docs/ 2>/dev/null || true
git diff --quiet -- smalltv-pomodoro/web.h || die "o web.h gerado é diferente do commitado: commite o painel gerado"

say "testes em C++ (handlers, histórico, GIF, JPEG)"
if command -v g++ >/dev/null && [ -z "${LOCALAPPDATA:-}" ]; then
  bash sim/testes.sh 2000
else  # Windows: gera os .cpp com o node daqui e roda no WSL
  mkdir -p build/testes
  node sim/security_test.cjs build/testes/sec.cpp
  node sim/stats_test.cjs build/testes/stats.cpp
  node sim/jpg_nomem_test.cjs build/testes/jpg_nomem.cpp
  node sim/portal_test.cjs build/testes/portal.cpp
  node sim/idioma_test.cjs build/testes/idioma.cpp
  node sim/telemetria_test.cjs build/testes/telemetria.cpp
  node sim/state_cfg_test.cjs build/testes/state_cfg.cpp
  node sim/wifi_ip_test.cjs build/testes/wifi_ip.cpp
  node sim/portal_retry_test.cjs build/testes/portal_retry.cpp
  node sim/painel_etag_test.cjs build/testes/painel_etag.cpp
  node sim/brilho_loop_test.cjs build/testes/brilho_loop.cpp
  L="/mnt/$(pwd -W | cut -c1 | tr 'A-Z' 'a-z')$(pwd -W | cut -c3-)"
  MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -c "GEN=$L/build/testes bash $L/sim/testes.sh 2000"
fi

say "firmware"
# Layout da flash (LAYOUT, padrão 4M2M; ver compilar.sh). O teto é o do linker; para quem a versão vai, decide a ponte
# (scripts/ponte.cjs): o que não cabe na janela de 1 MB do layout antigo só entra no "l2" do JSON (relógios 4M2M).
sh compilar.sh | grep -E "firmware|caberia|RELOGIOS|janela"
BIN=build/smalltv-pomodoro.ino.bin
GZ=$BIN.gz
grep -q "FW_VERSION" smalltv-pomodoro/app.h && grep -aq "$VER" "$BIN" || die "o binário não traz a versão $VER"
# Cabe na janela do layout antigo (firmware + .gz <= 1 MB)? Se sim, vira o topo do JSON: a ponte, que todos os painéis
# veem. Se não, vai para a pasta l2/ e para o campo "l2", sem tocar nos arquivos da ponte.
CABE=$(node -p 'require("./scripts/ponte.cjs").cabeJanela(+process.argv[1],+process.argv[2])?1:0' "$(wc -c < "$BIN")" "$(wc -c < "$GZ")")
if [ "$CABE" = 1 ]; then
  echo "cabe na janela de 1 MB do layout antigo: vai para todos os relógios (topo do JSON, ponte)"
else
  [ "${LAYOUT:-4M2M}" = 4M2M ] || die "não cabe na janela de 1 MB e o layout é $LAYOUT"
  [ $PONTE_RAMO = 0 ] || die "o release/ponte só publica versões que cabem na janela de 1 MB do layout antigo"
  # A primeira estável que não cabe na janela espera dois testes em aparelho: um relógio no 1.23.x subindo pela ponte
  # (migração para o 4M2M) e uma instalação real pelo "l2" (essa pode ser beta). Depois disso, esta trava sai do script.
  [ $BETA = 1 ] || [ "${S2_L2_TESTADOS:-}" = sim ] || die "estável maior que a janela antiga: rode com S2_L2_TESTADOS=sim só depois de testar a ponte (1.23.x → 4M2M) e o l2 num relógio"
  DIR=$DIR/l2
  echo "não cabe na janela de 1 MB do layout antigo: só para os relógios 4M2M (campo l2 do JSON, arquivos em $DIR/)"
fi
# Confere o .bin.gz do jeito que o eboot vai usá-lo (tamanho nos 4 últimos bytes, janela de 8 KB, nada depois do
# gzip, magic 0xE9). Um .gz assinado por dentro apagou o gerenciador de boot na 1.20.0.
node scripts/conferir-gz.cjs "$BIN" "$GZ" || die "o .bin.gz não é seguro para o eboot (veja acima)"

say "assinatura (à parte do firmware, nunca dentro dele)"
# A chave privada fica fora do repositório (~/.smalltv-pomodoro/ota-private.pem ou SMALLTV_SIGNING_KEY).
# O ota_key.h compilado precisa ser o da ota-public.pem: senão o relógio recusaria tudo o que assinamos.
cp smalltv-pomodoro/ota_key.h build/ota_key.h.antes
node scripts/assinar.cjs header >/dev/null
cmp -s smalltv-pomodoro/ota_key.h build/ota_key.h.antes || { mv build/ota_key.h.antes smalltv-pomodoro/ota_key.h; die "o ota_key.h não é o da ota-public.pem"; }
rm -f build/ota_key.h.antes
node -e 'if(!require("fs").readFileSync(process.argv[1]).includes(require("./scripts/assinar.cjs").rawKey().n))process.exit(1)' "$BIN" ||
  die "o binário não traz a chave pública de ota-public.pem"
node scripts/assinar.cjs sign "$BIN" "$GZ"
node scripts/assinar.cjs verify "$BIN" "$GZ"

say "site (gh-pages)"
site_temp
for f in $(node -p 'require("./web/out/panel.json").site.join(" ")'); do
  if [ -f "$W/panel/$f" ]; then
    cmp -s "web/out/$f" "$W/panel/$f" || die "panel/$f já existe no site com outro conteúdo (nunca sobrescrever)"
  else
    cp "web/out/$f" "$W/panel/$f"
    echo "novo no site: panel/$f"
  fi
done
mkdir -p "$W/$DIR"
cp "$BIN" "$W/$DIR/smalltv-pomodoro.bin"
cp "$GZ" "$W/$DIR/smalltv-pomodoro.bin.gz"
cp "$BIN.sig" "$W/$DIR/smalltv-pomodoro.bin.sig"
cp "$GZ.sig" "$W/$DIR/smalltv-pomodoro.bin.gz.sig"
PREFIX=${DIR#firmware}/; PREFIX=${PREFIX#/}  # firmware → "", firmware/beta/l2 → "beta/l2/"
node -e '
const fs=require("fs"),[w,dir,json,ver,notas,prefix,cabe]=process.argv.slice(1),p=require("./web/out/panel.json");
const j={version:ver,date:new Date().toISOString().slice(0,10),file:prefix+"smalltv-pomodoro.bin",size:fs.statSync(w+"/"+dir+"/smalltv-pomodoro.bin").size,
 notes:require("./"+notas),gz:prefix+"smalltv-pomodoro.bin.gz",gzsize:fs.statSync(w+"/"+dir+"/smalltv-pomodoro.bin.gz").size,...(process.env.LAYOUT||"4M2M")=="4M2M"?{layout:"4m2m"}:{},panel:p.panel,psri:p.psri,
 sig:fs.readFileSync(w+"/"+dir+"/smalltv-pomodoro.bin.sig").toString("base64"),gzsig:fs.readFileSync(w+"/"+dir+"/smalltv-pomodoro.bin.gz.sig").toString("base64")};
const ler=f=>fs.existsSync(w+"/"+f)?JSON.parse(fs.readFileSync(w+"/"+f,"utf8")):null;
const out=require("./scripts/ponte.cjs").montar({atual:ler(json),reserva:json=="firmware/beta.json"?ler("firmware/latest.json"):null,nova:j,cabe:cabe=="1"});
fs.writeFileSync(w+"/"+json,JSON.stringify(out,null,2)+"\n");const s=x=>JSON.stringify({version:x.version,size:x.size,gzsize:x.gzsize,file:x.file,panel:x.panel});
console.log(json+":",s(out),out.ponte?"(ponte)":"");if(out.l2)console.log("  l2 (só relógios 4M2M):",s(out.l2))' "$W" "$DIR" "$JSON" "$VER" "$NOTAS" "$PREFIX" "$CABE" ||
  die "a ponte não permite publicar esta versão (veja acima)"
PONTE=$(node -p 'require(process.argv[1]).version' "$W/$JSON")
# versão, contagens, galeria estática, SEO do <head> e sitemap.xml: tudo derivado dos JSON acima, do catalog/ e de faces_list.h
if [ -d sim/out/faces-i18n ]; then
  for d in sim/out/faces-i18n/*/; do
    [ -d "$d" ] || continue
    lg=$(basename "$d")
    mkdir -p "$W/img/faces/$lg"
    cp "$d"face-*.png "$W/img/faces/$lg/"
  done
fi
if [ -d sim/out/catalog-i18n ]; then
  for d in sim/out/catalog-i18n/*/; do
    [ -d "$d" ] || continue
    lg=$(basename "$d")
    mkdir -p "$W/catalog/$lg"
    cp "$d"*.png "$W/catalog/$lg/"
  done
fi
mkdir -p "$W/miniapps"
if [ -f docs/exemplos/index.json ]; then
  cp docs/exemplos/index.json "$W/miniapps/index.json"
  for f in $(node -e 'const j=require("./docs/exemplos/index.json");console.log((j.apps||[]).flatMap(a=>[a.file,a.preview,a.states].filter(Boolean)).join(" "))'); do
    if [ -f "docs/exemplos/$f" ]; then cp "docs/exemplos/$f" "$W/miniapps/$f"
    elif [ -f "sim/apps-seeds/$f" ]; then cp "sim/apps-seeds/$f" "$W/miniapps/$f"
    else die "loja de miniapps: $f está no index.json mas não existe"; fi
  done
  # arte MIT de terceiros nos mascotes do Uso de IA: a licença vai junto dos pacotes
  cp sim/apps-seeds/LICENSE-clawd-quest.txt sim/apps-seeds/LICENSE-token-tv.txt "$W/miniapps/"
fi
node scripts/noticias-page.cjs "$W" > /dev/null || die "não consegui gerar a página de novidades"  # antes do SEO: ele confere novidades.html
node scripts/site-seo.cjs "$W"
git -c core.autocrlf=false -C "$W" add -A
git -c core.autocrlf=false -C "$W" status --short

if [ $PUB = 0 ]; then
  say "ensaio concluído: nada foi enviado (para publicar: $0 $([ $BETA = 1 ] && echo '--beta ')--publicar)"
  exit 0
fi

say "enviando o site"
git -C "$W" commit -q -m "Publica firmware $VER ($KIND)"
git -C "$W" push -q origin HEAD:gh-pages

say "release $TAG"
TARGET=$(git rev-parse HEAD)
[ $BETA = 1 ] && git push -q origin "HEAD:refs/heads/release/$VER"
R=$(mktemp -d)
cp "$BIN" "$R/smalltv-pomodoro-$TAG.bin"
cp "$GZ" "$R/smalltv-pomodoro-$TAG.bin.gz"
cp "$BIN.sig" "$R/smalltv-pomodoro-$TAG.bin.sig"
cp "$GZ.sig" "$R/smalltv-pomodoro-$TAG.bin.gz.sig"
(cd "$R" && sha256sum smalltv-pomodoro-"$TAG".bin smalltv-pomodoro-"$TAG".bin.gz | sed 's/ \*/  /' > SHA256SUMS.txt)
notas_release "$NOTAS" "$CABE" "$PONTE" > "$R/notas.md"
gh release create "$TAG" -R "$REPO" --target "$TARGET" $([ $BETA = 1 ] && echo --prerelease || echo --latest) \
  --title "Pomodoro $VER" --notes-file "$R/notas.md" "$R"/smalltv-pomodoro-"$TAG".bin "$R"/smalltv-pomodoro-"$TAG".bin.gz "$R"/smalltv-pomodoro-"$TAG".bin.sig "$R"/smalltv-pomodoro-"$TAG".bin.gz.sig "$R"/SHA256SUMS.txt

# A página Versões lê as releases do GitHub: só agora a nova (estável ou de teste) entra nela. A release já saiu,
# então uma falha aqui só avisa; para refazer: node scripts/releases-page.cjs <cópia do gh-pages> e publicar o site.
say "página de versões"
if node scripts/releases-page.cjs "$W" > /dev/null; then
  git -c core.autocrlf=false -C "$W" add -A
  git -C "$W" diff --cached --quiet || { git -C "$W" commit -q -m "Site: Versões até a $VER" && git -C "$W" push -q origin HEAD:gh-pages; }
else
  echo "aviso: não consegui gerar a página de versões; a $VER ainda não aparece nela" >&2
fi

say "conferindo no ar"
for i in $(seq 1 40); do
  v=$(curl -s "$SITE/$JSON?x=$RANDOM" | node -e 'let s="";process.stdin.on("data",d=>s+=d).on("end",()=>{try{const j=JSON.parse(s);console.log(process.argv[1]=="1"?j.version:(j.l2||{}).version)}catch(e){}})' "$CABE")
  [ "$v" = "$VER" ] && break
  sleep 15
done
[ "$v" = "$VER" ] || die "o site ainda não mostra $VER em $JSON"
[ "$(curl -s "$SITE/$DIR/smalltv-pomodoro.bin.gz?x=$RANDOM" | sha256sum | cut -c1-64)" = "$(sha256sum "$GZ" | cut -c1-64)" ] || die "o .bin.gz no site é diferente do compilado"
P=$(node -p 'require("./web/out/panel.json").panel')
[ "$(curl -s "$SITE/panel/$P" | sha256sum | cut -c1-24)" = "$(echo "$P" | sed 's/panel-\(.*\)\.html\.gz/\1/')" ] || die "o painel no site não confere com o hash"
say "publicado: $VER ($KIND) — $SITE/$JSON"
