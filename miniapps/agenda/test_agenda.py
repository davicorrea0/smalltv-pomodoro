"""Testes da Agenda (só biblioteca padrão; nenhuma rede de verdade, calendários inventados).

Rodar da raiz do repositório:  python -I miniapps/agenda/test_agenda.py
"""
import contextlib
import importlib.util
import io
import json
import os
import tempfile
import types
import unittest
import urllib.error
from datetime import datetime, timedelta, timezone

AQUI = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("agenda", os.path.join(AQUI, "agenda.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
ical = m.ical

CHAVE = "0123456789abcdef0123456789abcdef"
URL = "https://calendar.example.com/ical/pessoa/private-SEGREDO0123/basic.ics"
UTC = timezone.utc

SP = """BEGIN:VTIMEZONE
TZID:America/Sao_Paulo
BEGIN:STANDARD
TZOFFSETFROM:-0300
TZOFFSETTO:-0300
DTSTART:19700101T000000
END:STANDARD
END:VTIMEZONE"""
NY = """BEGIN:VTIMEZONE
TZID:Eastern Standard Time
BEGIN:DAYLIGHT
TZOFFSETFROM:-0500
TZOFFSETTO:-0400
DTSTART:20070311T020000
RRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=2SU
END:DAYLIGHT
BEGIN:STANDARD
TZOFFSETFROM:-0400
TZOFFSETTO:-0500
DTSTART:20071104T020000
RRULE:FREQ=YEARLY;BYMONTH=11;BYDAY=1SU
END:STANDARD
END:VTIMEZONE"""


def ev(*linhas, uid="u1", titulo="Teste"):
    return "\n".join(["BEGIN:VEVENT", "UID:" + uid, "SUMMARY:" + titulo, *linhas, "END:VEVENT"])


def cal(*partes):
    return "\r\n".join(["BEGIN:VCALENDAR", *"\n".join(partes).split("\n"), "END:VCALENDAR", ""])


def u(*a):
    return datetime(*a, tzinfo=UTC)


def inicios(texto, de, ate):
    achados, falhas = ical.eventos(texto, de, ate)
    return [e.inicio.strftime("%Y-%m-%d %H:%M") for e in achados], falhas


class Calendario(unittest.TestCase):
    def rr(self, inicio, regra, de, ate, *extra):
        r, falhas = inicios(cal(ev("DTSTART:" + inicio, "DURATION:PT30M", "RRULE:" + regra, *extra)), de, ate)
        self.assertEqual(falhas, 0)
        return [x[:10] for x in r]

    def test_utc_fuso_e_horario_de_verao(self):
        t = cal(SP, NY, ev("DTSTART:20261224T150000Z", "DTEND:20261224T160000Z"),
                ev("DTSTART;TZID=America/Sao_Paulo:20261224T150000", "DTEND;TZID=America/Sao_Paulo:20261224T160000", uid="b"),
                ev('DTSTART;TZID="Eastern Standard Time":20261224T150000', uid="c"))
        self.assertEqual(inicios(t, u(2026, 12, 24), u(2026, 12, 25)), (["2026-12-24 15:00", "2026-12-24 18:00", "2026-12-24 20:00"], 0))
        semanal = cal(NY, ev("DTSTART;TZID=Eastern Standard Time:20261026T090000", "RRULE:FREQ=WEEKLY"))
        self.assertEqual(inicios(semanal, u(2026, 10, 26), u(2026, 11, 4))[0], ["2026-10-26 13:00", "2026-11-02 14:00"])  # 09:00 lá, sempre

    def test_fuso_desconhecido_e_contado_nao_chutado(self):
        self.assertEqual(inicios(cal(ev("DTSTART;TZID=Fuso Inventado:20261224T150000")), u(2026, 12, 24), u(2026, 12, 25)), ([], 1))

    def test_diaria_semanal(self):
        self.assertEqual(self.rr("20200101T120000Z", "FREQ=DAILY", u(2026, 12, 24), u(2026, 12, 26)), ["2026-12-24", "2026-12-25"])
        self.assertEqual(self.rr("20261201T120000Z", "FREQ=DAILY;INTERVAL=10", u(2026, 12, 1), u(2027, 1, 1)), ["2026-12-01", "2026-12-11", "2026-12-21", "2026-12-31"])
        self.assertEqual(self.rr("20261202T120000Z", "FREQ=WEEKLY;BYDAY=MO,WE,FR", u(2026, 12, 1), u(2026, 12, 9)), ["2026-12-02", "2026-12-04", "2026-12-07"])
        # semana sim, semana não: o começo da semana (WKST) muda o resultado (exemplo do RFC 5545)
        self.assertEqual(self.rr("19970805T090000Z", "FREQ=WEEKLY;INTERVAL=2;COUNT=4;BYDAY=TU,SU;WKST=MO", u(1997, 8, 1), u(1997, 10, 1)), ["1997-08-05", "1997-08-10", "1997-08-19", "1997-08-24"])
        self.assertEqual(self.rr("19970805T090000Z", "FREQ=WEEKLY;INTERVAL=2;COUNT=4;BYDAY=TU,SU;WKST=SU", u(1997, 8, 1), u(1997, 10, 1)), ["1997-08-05", "1997-08-17", "1997-08-19", "1997-08-31"])

    def test_mensal_anual(self):
        self.assertEqual(self.rr("20260131T120000Z", "FREQ=MONTHLY", u(2026, 1, 1), u(2026, 6, 1)), ["2026-01-31", "2026-03-31", "2026-05-31"])
        self.assertEqual(self.rr("20260130T120000Z", "FREQ=MONTHLY;BYMONTHDAY=-1", u(2026, 1, 1), u(2026, 4, 1)), ["2026-01-31", "2026-02-28", "2026-03-31"])
        self.assertEqual(self.rr("20261001T120000Z", "FREQ=MONTHLY;BYDAY=2TU,-1FR", u(2026, 10, 1), u(2026, 12, 1)), ["2026-10-13", "2026-10-30", "2026-11-10", "2026-11-27"])
        self.assertEqual(self.rr("20261001T120000Z", "FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1", u(2026, 10, 1), u(2027, 1, 1)), ["2026-10-30", "2026-11-30", "2026-12-31"])
        self.assertEqual(self.rr("20240229T120000Z", "FREQ=YEARLY", u(2024, 1, 1), u(2029, 1, 1)), ["2024-02-29", "2028-02-29"])
        self.assertEqual(self.rr("20201126T120000Z", "FREQ=YEARLY;BYMONTH=11;BYDAY=4TH", u(2026, 1, 1), u(2027, 1, 1)), ["2026-11-26"])

    def test_fim_da_recorrencia(self):
        self.assertEqual(self.rr("20261220T120000Z", "FREQ=DAILY;COUNT=3", u(2026, 12, 1), u(2027, 1, 1)), ["2026-12-20", "2026-12-21", "2026-12-22"])
        self.assertEqual(self.rr("20261220T120000Z", "FREQ=DAILY;UNTIL=20261221T120000Z", u(2026, 12, 1), u(2027, 1, 1)), ["2026-12-20", "2026-12-21"])
        self.assertEqual(self.rr("20261220T120000Z", "FREQ=DAILY;UNTIL=20261221T115959Z", u(2026, 12, 1), u(2027, 1, 1)), ["2026-12-20"])
        # a data pulada conta no COUNT
        self.assertEqual(self.rr("20261220T120000Z", "FREQ=DAILY;COUNT=3", u(2026, 12, 1), u(2027, 1, 1), "EXDATE:20261221T120000Z"), ["2026-12-20", "2026-12-22"])

    def test_ocorrencia_movida_e_cancelada(self):
        base = ev("DTSTART:20261221T120000Z", "DURATION:PT1H", "RRULE:FREQ=DAILY;COUNT=4")
        movida = ev("RECURRENCE-ID:20261222T120000Z", "DTSTART:20261222T170000Z", "DURATION:PT1H", titulo="Movida")
        cancelada = ev("RECURRENCE-ID:20261223T120000Z", "DTSTART:20261223T120000Z", "STATUS:CANCELLED")
        self.assertEqual(inicios(cal(base, movida, cancelada), u(2026, 12, 21), u(2026, 12, 25)), (["2026-12-21 12:00", "2026-12-22 17:00", "2026-12-24 12:00"], 0))
        self.assertEqual(inicios(cal(ev("DTSTART:20261224T120000Z", "STATUS:CANCELLED")), u(2026, 12, 24), u(2026, 12, 25)), ([], 0))

    def test_o_que_nao_entende_e_contado(self):
        for regra in ("FREQ=HOURLY", "FREQ=YEARLY;BYWEEKNO=20", "FREQ=DAILY;INTERVAL=0", "FREQ=DAILY;COUNT=x", "BYDAY=MO", "FREQ=WEEKLY;BYDAY=ZZ"):
            t = cal(ev("DTSTART:20261224T120000Z", "RRULE:" + regra), ev("DTSTART:20261224T130000Z", uid="b"))
            self.assertEqual(inicios(t, u(2026, 12, 24), u(2026, 12, 25)), (["2026-12-24 13:00"], 1), regra)

    def test_dobra_escape_e_alarme(self):
        t = "BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nDTSTART:20261224T120000Z\r\nSUMMARY:Almoço\\, c\r\n om Ana\\nsala 2\r\nBEGIN:VALARM\r\nSUMMARY:alarme\r\nEND:VALARM\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n"
        self.assertEqual(ical.eventos(t, u(2026, 12, 24), u(2026, 12, 25))[0][0].titulo, "Almoço, com Ana\nsala 2")

    def test_nao_e_calendario(self):
        with self.assertRaises(ValueError):
            ical.eventos("<html>entre</html>", u(2026, 12, 24), u(2026, 12, 25))


def local(h, mi, s=0):
    """Hoje de teste (24/12/2026) no fuso deste PC."""
    return datetime(2026, 12, 24, h, mi, s).timestamp()


def em(h, mi, dur=60, uid="u", titulo="Reunião", *extra):
    i = datetime.fromtimestamp(local(h, mi), UTC)
    return ev(i.strftime("DTSTART:%Y%m%dT%H%M%SZ"), (i + timedelta(minutes=dur)).strftime("DTEND:%Y%m%dT%H%M%SZ"), *extra, uid=uid, titulo=titulo)


def tela(agora, *eventos_, titulo=True):
    v, falhas = m.escolher(cal(*eventos_), agora, titulo)
    assert falhas == 0
    return v["ag_h"], v["ag_t"]


class Escolha(unittest.TestCase):
    def test_caminho_de_um_compromisso(self):
        e = em(15, 0)
        for h, mi, s, esperado in ((9, 0, 0, "15:00"), (14, 44, 59, "15:00"), (14, 45, 0, "15"), (14, 58, 30, "2"), (14, 59, 59, "1"),
                                   (15, 0, 0, "AGORA"), (15, 59, 59, "AGORA")):
            self.assertEqual(tela(local(h, mi, s), e), (esperado, "Reunião"), (h, mi, s))
        self.assertEqual(tela(local(16, 0), e), ("LIVRE", ""))

    def test_quem_ganha(self):
        bloco, reuniao = em(8, 0, 600, "a", "Trabalho"), em(15, 0, 60, "b", "Dentista")
        self.assertEqual(tela(local(10, 0), bloco, reuniao), ("AGORA", "Trabalho"))
        self.assertEqual(tela(local(14, 50), bloco, reuniao), ("10", "Dentista"))
        self.assertEqual(tela(local(15, 30), bloco, reuniao), ("AGORA", "Dentista"))

    def test_dia_inteiro_so_quando_nao_ha_hora(self):
        natal = ev("DTSTART;VALUE=DATE:20261224", "DTEND;VALUE=DATE:20261225", titulo="Véspera")
        self.assertEqual(tela(local(9, 0), natal), ("DIA", "Véspera"))
        self.assertEqual(tela(local(23, 59), natal), ("DIA", "Véspera"))
        self.assertEqual(tela(local(9, 0), natal, em(20, 0)), ("20:00", "Reunião"))
        ontem = ev("DTSTART;VALUE=DATE:20261223", "DTEND;VALUE=DATE:20261224")
        self.assertEqual(tela(local(9, 0), ontem), ("LIVRE", ""))
        aniversario = ev("DTSTART;VALUE=DATE:19901224", "RRULE:FREQ=YEARLY", titulo="Aniversário")
        self.assertEqual(tela(local(9, 0), aniversario), ("DIA", "Aniversário"))

    def test_amanha_nao_aparece(self):
        amanha = datetime.fromtimestamp(local(9, 0), UTC) + timedelta(days=1)
        self.assertEqual(tela(local(9, 0), ev(amanha.strftime("DTSTART:%Y%m%dT%H%M%SZ"))), ("LIVRE", ""))

    def test_titulo(self):
        self.assertEqual(m.titulo_curto("Reunião de equipe do trimestre"), "Reunião de equipe.")
        for bruto in ("ação ação ação ação ação", "çççççççççççççççççççççç", "совещание команды сегодня", "x" * 99, '"aspas" e \\barra'):
            t = m.titulo_curto(bruto)
            self.assertLessEqual(len(t), 18)
            self.assertLessEqual(len(t.encode()), 24, t)
        self.assertEqual(m.titulo_curto("🎂  Festa\n da Ana 🎉"), "Festa da Ana")
        for vazio in ("", "🎂🎉", "会議", " - "):
            self.assertEqual(m.titulo_curto(vazio), "Compromisso")

    def test_privacidade(self):
        self.assertEqual(tela(local(9, 0), em(15, 0, 60, "u", "Consulta", "CLASS:PRIVATE")), ("15:00", "Compromisso"))
        self.assertEqual(tela(local(9, 0), em(15, 0, 60, "u", "Consulta"), titulo=False), ("15:00", "Compromisso"))


class Resp(io.BytesIO):
    status = 200


def servidor(r):
    def abrir(req, timeout=None):
        if isinstance(r, int):
            raise urllib.error.HTTPError(req.full_url, r, "erro", {}, io.BytesIO(b""))
        if isinstance(r, Exception):
            raise r
        return Resp(r.encode())
    return abrir


class Ciclo(unittest.TestCase):
    def setUp(self):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.d = d.name
        ambiente = dict(os.environ)
        self.addCleanup(lambda: (os.environ.clear(), os.environ.update(ambiente)))
        os.environ["SMALLTV_CHAVE"] = CHAVE
        self.args = types.SimpleNamespace(relogio="192.168.0.50", ttl=m.TTL_PADRAO, uma_vez=True, sem_titulo=False)
        self.enviados, self.saida = [], io.StringIO()
        with contextlib.redirect_stdout(self.saida):
            m.cmd_configurar(self.args, lambda _: URL, self.d)

    def relogio(self, req, timeout=None):
        self.enviados.append((req.full_url, json.loads(req.data)))
        return Resp(b"ok")

    def enviar(self, r, agora):
        with contextlib.redirect_stdout(self.saida):
            return m.cmd_enviar(self.args, lambda: agora, None, servidor(r), self.relogio, self.d)

    def test_so_titulo_e_hora_vao_ao_relogio(self):
        e = em(15, 0, 60, "id-interno", "Dentista", "LOCATION:Rua Secreta 10", "DESCRIPTION:detalhe", "ATTENDEE:mailto:a@example.com")
        self.assertEqual(self.enviar(cal(e), local(9, 0)), 0)
        self.assertEqual(self.enviados, [("http://192.168.0.50/api/apps/data", {"ttl": 900, "values": {"ag_h": "15:00", "ag_t": "Dentista"}})])

    def test_endereco_e_titulo_nunca_em_log(self):
        self.enviar(cal(em(15, 0, titulo="Dentista")), local(9, 0))
        for r in (404, 302, 500, urllib.error.URLError(OSError("falha em " + URL)), "<html>"):
            self.assertEqual(self.enviar(r, local(9, 0)), 1, r)
            self.assertEqual(self.enviados[-1][1]["values"], {"ag_h": "--", "ag_t": ""})
        with open(os.path.join(self.d, "ultimo.txt"), encoding="utf-8") as f:
            tudo = self.saida.getvalue() + f.read()
        for segredo in ("SEGREDO0123", "calendar.example.com", CHAVE, "Dentista"):
            self.assertNotIn(segredo, tudo)

    def test_calendario_na_memoria_vale_2_h(self):
        bom = m.Leitor({"url": URL, "titulo": True}, servidor(cal(em(15, 0))))
        t = int(local(9, 0))
        bom.atualizar(t)
        bom.abrir = servidor(500)
        self.assertEqual(len(bom.atualizar(t + m.INTERVALO)), 1)
        self.assertEqual(bom.atualizar(t + m.INTERVALO + m.ESPERA_ERRO), [])  # a mesma falha avisa uma vez
        self.assertEqual(bom.valores(t + m.IDADE_MAX)["ag_h"], "15:00")
        self.assertEqual(bom.valores(t + m.IDADE_MAX + 1)["ag_h"], "--")

    def test_enderecos(self):
        self.assertEqual(m.validar_url(" webcal://p1.icloud.com/x "), "https://p1.icloud.com/x")
        for ruim in ("http://a.com/x", "file:///c:/x", "https://u:s@a.com/", "https://a.com:8443/", "https://a.com/a b", "", None, "https://"):
            with self.assertRaises(ValueError) as e:
                m.validar_url(ruim)
            self.assertNotIn("a.com", str(e.exception))

    def test_relogio_so_na_rede_local(self):
        for ruim in ("8.8.8.8", "exemplo.com", ""):
            with self.assertRaises(ValueError):
                m.destino_seguro(ruim)


class Pacote(unittest.TestCase):
    def test_so_os_dois_campos(self):
        import re
        with open(os.path.join(AQUI, "agenda.json"), encoding="utf-8") as f:
            self.assertEqual(set(re.findall(r"x\.([a-z0-9_]+)", f.read())), {m.CAMPO_HORA, m.CAMPO_TITULO})


if __name__ == "__main__":
    unittest.main()
