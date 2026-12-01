# Próximo passo: validar o executável no Windows antes de distribuir.
# Para experimentar, descomente o bloco e rode:
#   python -m PyInstaller miniapps/companheiro/companheiro.spec
#
# from pathlib import Path
#
# pasta = Path(SPECPATH).resolve()
# a = Analysis(
#     [str(pasta / "companheiro.py")],
#     pathex=[str(pasta.parents[1])],
# )
# pyz = PYZ(a.pure)
# exe = EXE(
#     pyz, a.scripts, a.binaries, a.datas, [],
#     name="SmallTV Companheiro", console=False, upx=False,
# )
