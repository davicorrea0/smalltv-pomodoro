"""Leitor de iCalendar (RFC 5545) para o miniapp Agenda: o que acontece entre dois instantes. Só biblioteca padrão.

Cobre o que o Google Agenda, o Outlook e o iCloud exportam: horário UTC, com fuso (VTIMEZONE do próprio arquivo) e sem
fuso, dia inteiro, DURATION, RRULE (diária, semanal, mensal e anual), RDATE, EXDATE, ocorrência alterada
(RECURRENCE-ID) e cancelada. Regra que ele não sabe ler vira Naolido: o evento fica de fora e é contado, nunca chutado.
"""
import calendar
import re
from datetime import date, datetime, timedelta, timezone

DIAS = {"MO": 0, "TU": 1, "WE": 2, "TH": 3, "FR": 4, "SA": 5, "SU": 6}
PARTES_RRULE = {"FREQ", "INTERVAL", "COUNT", "UNTIL", "BYDAY", "BYMONTHDAY", "BYMONTH", "BYSETPOS", "WKST"}
MAX_VOLTAS = 50000  # períodos por regra: uma diária de mais de um século


class Naolido(ValueError):
    """Trecho do calendário que este leitor não cobre."""


class Evento:
    def __init__(self, inicio, fim, titulo, dia_inteiro, privado):
        self.inicio, self.fim, self.titulo, self.dia_inteiro, self.privado = inicio, fim, titulo, dia_inteiro, privado


# ---------- linhas e componentes ----------

def _linhas(texto):
    """Desfaz a dobra (linha que continua começa com espaço ou tab)."""
    return re.sub(r"\r?\n[ \t]", "", texto).splitlines()


def _propriedade(linha):
    """NOME;PARAM=VALOR:conteúdo, respeitando aspas nos parâmetros."""
    aspas = False
    for i, c in enumerate(linha):
        if c == '"':
            aspas = not aspas
        elif c == ":" and not aspas:
            cab, valor = linha[:i], linha[i + 1:]
            break
    else:
        return None
    partes = re.findall(r'(?:[^;"]|"[^"]*")+', cab)
    if not partes:
        return None
    params = {}
    for p in partes[1:]:
        k, _, v = p.partition("=")
        params[k.upper()] = v.strip('"')
    return partes[0].upper(), params, valor


def _componentes(texto):
    """Árvore: cada componente é {"nome", "props": {NOME: [(params, valor)]}, "filhos"}."""
    raiz = {"nome": "", "props": {}, "filhos": []}
    pilha = [raiz]
    for linha in _linhas(texto):
        p = _propriedade(linha)
        if not p:
            continue
        nome, params, valor = p
        if nome == "BEGIN":
            novo = {"nome": valor.strip().upper(), "props": {}, "filhos": []}
            pilha[-1]["filhos"].append(novo)
            pilha.append(novo)
        elif nome == "END":
            if len(pilha) > 1:
                pilha.pop()
        else:
            pilha[-1]["props"].setdefault(nome, []).append((params, valor))
    return raiz


def _um(comp, nome):
    v = comp["props"].get(nome)
    return v[0] if v else None


def _texto(v):
    return re.sub(r"\\(.)", lambda m: "\n" if m[1] in "nN" else m[1], v)


# ---------- datas e fusos ----------

def _ler_data(v):
    """(date) ou (datetime sem fuso, é_utc)."""
    v = v.strip()
    m = re.fullmatch(r"(\d{4})(\d\d)(\d\d)(?:T(\d\d)(\d\d)(\d\d)(Z?))?", v)
    if not m:
        raise Naolido("data")
    try:
        if m[4] is None:
            return date(int(m[1]), int(m[2]), int(m[3])), False
        return datetime(int(m[1]), int(m[2]), int(m[3]), int(m[4]), int(m[5]), min(int(m[6]), 59)), bool(m[7])
    except ValueError:
        raise Naolido("data") from None


def _deslocamento(v):
    m = re.fullmatch(r"([+-])(\d\d)(\d\d)(\d\d)?", v.strip())
    if not m:
        raise Naolido("fuso")
    d = timedelta(hours=int(m[2]), minutes=int(m[3]), seconds=int(m[4] or 0))
    return -d if m[1] == "-" else d


def _duracao(v):
    m = re.fullmatch(r"([+-]?)P(?:(\d+)W)?(?:(\d+)D)?(?:T(?:(\d+)H)?(?:(\d+)M)?(?:(\d+)S)?)?", v.strip())
    if not m or m[1] == "-":
        raise Naolido("duração")
    n = [int(x or 0) for x in m.groups()[1:]]
    return timedelta(weeks=n[0], days=n[1], hours=n[2], minutes=n[3], seconds=n[4])


class _Fuso:
    """Fuso de um VTIMEZONE: vale a última mudança (STANDARD/DAYLIGHT) antes do horário local."""

    def __init__(self, comp, ate):
        self.mudancas = []
        antes = []
        for obs in comp["filhos"]:
            if obs["nome"] not in ("STANDARD", "DAYLIGHT"):
                continue
            ini, _ = _ler_data(_um(obs, "DTSTART")[1])
            para, de = _deslocamento(_um(obs, "TZOFFSETTO")[1]), _deslocamento(_um(obs, "TZOFFSETFROM")[1])
            quando = [ini]
            regra = _um(obs, "RRULE")
            if regra:
                quando += list(_expandir(ini, _regra(regra[1]), ate, lambda d, _f=de: (d - _f).replace(tzinfo=timezone.utc)))
            for _params, lista in obs["props"].get("RDATE", []):
                quando += [d for d, _ in (_ler_data(x) for x in lista.split(",")) if isinstance(d, datetime)]
            self.mudancas += [(q, para) for q in quando]
            antes.append((ini, de))
        if not self.mudancas:
            raise Naolido("fuso")
        self.mudancas.sort(key=lambda m: m[0])
        self.antes = min(antes, key=lambda a: a[0])[1]

    def utc(self, local):
        d = self.antes
        for quando, para in self.mudancas:
            if quando > local:
                break
            d = para
        return (local - d).replace(tzinfo=timezone.utc)


def _utc_do_sistema(local):
    """Horário sem fuso: o deste PC."""
    return local.astimezone(timezone.utc)


# ---------- recorrência ----------

def _regra(v):
    r = {}
    for parte in v.strip().split(";"):
        if parte:
            k, _, x = parte.partition("=")
            r[k.upper()] = x.upper()
    if set(r) - PARTES_RRULE or r.get("FREQ") not in ("DAILY", "WEEKLY", "MONTHLY", "YEARLY"):
        raise Naolido("recorrência")
    try:
        saida = {"freq": r["FREQ"], "cada": int(r.get("INTERVAL", 1)), "total": int(r["COUNT"]) if "COUNT" in r else None,
                 "ate": _ler_data(r["UNTIL"]) if "UNTIL" in r else None, "semana": DIAS[r.get("WKST", "MO")],
                 "dias_mes": [int(x) for x in r["BYMONTHDAY"].split(",")] if "BYMONTHDAY" in r else [],
                 "meses": [int(x) for x in r["BYMONTH"].split(",")] if "BYMONTH" in r else [],
                 "pos": [int(x) for x in r["BYSETPOS"].split(",")] if "BYSETPOS" in r else [], "dias": []}
        for x in r["BYDAY"].split(",") if "BYDAY" in r else []:
            m = re.fullmatch(r"([+-]?\d+)?(MO|TU|WE|TH|FR|SA|SU)", x)
            if not m:
                raise Naolido("recorrência")
            saida["dias"].append((int(m[1]) if m[1] else 0, DIAS[m[2]]))
    except (KeyError, ValueError):
        raise Naolido("recorrência") from None
    if saida["cada"] < 1 or (saida["freq"] in ("DAILY", "WEEKLY") and any(n for n, _ in saida["dias"])) \
            or (saida["freq"] == "WEEKLY" and saida["dias_mes"]):
        raise Naolido("recorrência")
    return saida


def _dias_do_mes(ano, mes, r, dia_padrao):
    """Dias do mês que a regra pede (BYMONTHDAY e BYDAY juntos valem os dois)."""
    total = calendar.monthrange(ano, mes)[1]
    por_numero = {d if d > 0 else total + 1 + d for d in r["dias_mes"]} & set(range(1, total + 1))
    por_semana = set()
    for n, dia in r["dias"]:
        iguais = [d for d in range(1, total + 1) if date(ano, mes, d).weekday() == dia]
        if n == 0:
            por_semana.update(iguais)
        elif abs(n) <= len(iguais):
            por_semana.add(iguais[n - 1 if n > 0 else n])
    if r["dias_mes"] and r["dias"]:
        return sorted(por_numero & por_semana)
    if r["dias_mes"]:
        return sorted(por_numero)
    if r["dias"]:
        return sorted(por_semana)
    return [dia_padrao] if dia_padrao <= total else []


def _periodos(ini, r):
    """Dias candidatos de cada período (dia, semana, mês ou ano), já com os filtros da regra."""
    base, cada = ini.date(), r["cada"]
    semana0 = base - timedelta(days=(base.weekday() - r["semana"]) % 7)
    for k in range(MAX_VOLTAS):
        try:
            if r["freq"] == "DAILY":
                d = base + timedelta(days=k * cada)
                total = calendar.monthrange(d.year, d.month)[1]
                serve = (not r["dias"] or d.weekday() in {x for _, x in r["dias"]}) and \
                        (not r["dias_mes"] or d.day in r["dias_mes"] or d.day - total - 1 in r["dias_mes"])
                dias, primeiro = [d] if serve else [], d
            elif r["freq"] == "WEEKLY":
                s = primeiro = semana0 + timedelta(weeks=k * cada)
                quais = {x for _, x in r["dias"]} or {base.weekday()}
                dias = [s + timedelta(days=i) for i in range(7) if (s + timedelta(days=i)).weekday() in quais]
            elif r["freq"] == "MONTHLY":
                m = base.year * 12 + base.month - 1 + k * cada
                ano, mes = m // 12, m % 12 + 1
                primeiro = date(ano, mes, 1)
                dias = [date(ano, mes, d) for d in _dias_do_mes(ano, mes, r, base.day)]
            else:
                ano = base.year + k * cada
                primeiro = date(ano, 1, 1)
                if r["dias"] and not r["meses"]:
                    raise Naolido("recorrência")  # n-ésimo dia da semana do ano: ninguém exporta assim
                meses = r["meses"] or ([base.month] if not r["dias_mes"] else range(1, 13))
                dias = [date(ano, mes, d) for mes in sorted(meses) for d in _dias_do_mes(ano, mes, r, base.day)]
        except (OverflowError, ValueError) as e:
            if isinstance(e, Naolido):
                raise
            return
        if r["meses"]:
            dias = [d for d in dias if d.month in r["meses"]]
        if r["pos"]:
            dias = sorted({dias[p - 1 if p > 0 else p] for p in r["pos"] if p and abs(p) <= len(dias)})
        yield primeiro, dias
    raise Naolido("recorrência longa demais")


def _expandir(ini, r, limite, para_utc):
    """Ocorrências (horário local, sem fuso) de `ini` até `limite`."""
    n = 0
    for primeiro, dias in _periodos(ini, r):
        if datetime.combine(primeiro, ini.time()) > limite:
            return
        for d in dias:
            q = datetime.combine(d, ini.time())
            if q < ini:
                continue
            if r["ate"]:
                fim, utc = r["ate"]
                if not isinstance(fim, datetime):
                    passou = d > fim
                elif utc:
                    passou = para_utc(q) > fim.replace(tzinfo=timezone.utc)
                else:
                    passou = q > fim
                if passou:
                    return
            n += 1
            if r["total"] is not None and n > r["total"]:
                return
            if q > limite:
                return
            yield q


# ---------- eventos ----------

def eventos(texto, de, ate):
    """Eventos que tocam o intervalo [de, ate), dois datetimes com fuso. Devolve (lista por início, quantos não deu para ler)."""
    raiz = _componentes(texto)
    calendarios = [c for c in raiz["filhos"] if c["nome"] == "VCALENDAR"]
    if not calendarios:
        raise ValueError("não é um calendário iCal")
    achados, falhas = [], 0
    limite = ate.astimezone(timezone.utc).replace(tzinfo=None) + timedelta(days=2)  # folga para qualquer fuso
    for cal in calendarios:
        fusos = {}
        for c in cal["filhos"]:
            if c["nome"] == "VTIMEZONE" and _um(c, "TZID"):
                try:
                    fusos[_um(c, "TZID")[1].strip()] = _Fuso(c, limite)
                except (Naolido, TypeError):
                    pass  # só faz falta se algum evento usar: aí ele é contado abaixo

        def conversor(params, utc, _fusos=fusos):
            if utc:
                return lambda d: d.replace(tzinfo=timezone.utc)
            nome = params.get("TZID")
            if not nome:
                return _utc_do_sistema
            if nome in _fusos:
                return _fusos[nome].utc
            try:
                from zoneinfo import ZoneInfo
                z = ZoneInfo(nome)
            except Exception:
                raise Naolido("fuso") from None
            return lambda d: d.replace(tzinfo=z).astimezone(timezone.utc)

        def instante(params, valor):
            """(chave comparável, datetime local, conversor, é dia inteiro)"""
            d, utc = _ler_data(valor)
            if not isinstance(d, datetime):
                local = datetime(d.year, d.month, d.day)
                return _utc_do_sistema(local), local, _utc_do_sistema, True
            conv = conversor(params, utc)
            return conv(d), d, conv, False

        todos = [c for c in cal["filhos"] if c["nome"] == "VEVENT" and _um(c, "DTSTART")]
        trocadas = {}  # (uid) -> ocorrências substituídas por um VEVENT com RECURRENCE-ID
        for c in todos:
            rid = _um(c, "RECURRENCE-ID")
            if rid:
                try:
                    trocadas.setdefault((_um(c, "UID") or ({}, ""))[1], set()).add(instante(*rid)[0])
                except Naolido:
                    falhas += 1
        for c in todos:
            if (_um(c, "STATUS") or ({}, ""))[1].strip().upper() == "CANCELLED":
                continue
            try:
                achados += _do_evento(c, instante, trocadas, de, ate, limite)
            except Naolido:
                falhas += 1
    achados.sort(key=lambda e: (e.inicio, e.fim))
    return achados, falhas


def _do_evento(c, instante, trocadas, de, ate, limite):
    params, valor = _um(c, "DTSTART")
    chave, local, conv, dia_inteiro = instante(params, valor)
    if _um(c, "DTEND"):
        fim, fim_local, _, _ = instante(*_um(c, "DTEND"))
        duracao = fim_local - local if dia_inteiro else fim - chave
    elif _um(c, "DURATION"):
        duracao = _duracao(_um(c, "DURATION")[1])
    else:
        duracao = timedelta(days=1) if dia_inteiro else timedelta(0)
    if duracao < timedelta(0):
        raise Naolido("fim antes do início")
    altera = _um(c, "RECURRENCE-ID")
    regras = c["props"].get("RRULE", []) if not altera else []
    if len(regras) > 1 or c["props"].get("EXRULE"):
        raise Naolido("recorrência")
    locais = [(d, conv) for d in _expandir(local, _regra(regras[0][1]), limite, conv)] if regras else [(local, conv)]
    fora = set() if altera else set(trocadas.get((_um(c, "UID") or ({}, ""))[1], ()))
    if not altera:
        for p, lista in c["props"].get("RDATE", []):
            if p.get("VALUE", "").upper() == "PERIOD":
                raise Naolido("recorrência")
            for v in lista.split(","):
                _, d, outro, _ = instante(p, v)
                locais.append((d, outro))
        for p, lista in c["props"].get("EXDATE", []):
            fora |= {instante(p, v)[0] for v in lista.split(",") if v.strip()}
    titulo = _texto((_um(c, "SUMMARY") or ({}, ""))[1])
    privado = (_um(c, "CLASS") or ({}, ""))[1].strip().upper() in ("PRIVATE", "CONFIDENTIAL")
    saida, vistos = [], set()
    for d, para_utc in locais:
        ini = para_utc(d)
        # dia inteiro soma no calendário: o dia da mudança de horário tem 23 ou 25 h
        fim = para_utc(d + duracao) if dia_inteiro else ini + duracao
        if ini in fora or ini in vistos:
            continue
        vistos.add(ini)
        if ini < ate and (fim > de or (fim == ini and ini >= de)):
            saida.append(Evento(ini, fim, titulo, dia_inteiro, privado))
    return saida
