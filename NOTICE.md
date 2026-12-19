# Marca e créditos

[English](#english) · [SMB Display](README.md)

**SMB Display** é um projeto da [SIMBAproduz](https://simbaproduz.com). Copyright © 2026 SIMBAproduz.

O código e os documentos que o acompanham usam a [licença MIT](LICENSE). A SIMBAproduz reserva os direitos sobre suas marcas e a [logo oficial](.github/logo.png). Essa logo fica fora da licença MIT. Se você distribuir uma versão própria, use uma identidade que a diferencie da versão oficial e mantenha o aviso de copyright do código.

A implementação usa C++20, Win32, GDI+ e componentes do Windows SDK. Não há bibliotecas de terceiros incorporadas ao repositório. O FancyZones, do Microsoft PowerToys, foi uma referência de uso para o gesto de encaixe com Shift. O SMB Display implementa seu próprio editor, sua geometria e seu mecanismo de encaixe.

As [imagens do editor](docs/media) usam duas telas fictícias. Os testes desenham os painéis diretamente em memória. A animação usa o simulador de movimento do aplicativo e foi codificada com FFmpeg. FFmpeg não é necessário para compilar ou usar o programa.

## English

**SMB Display** is a [SIMBAproduz](https://simbaproduz.com) project. Copyright © 2026 SIMBAproduz.

The code and accompanying documentation use the [MIT license](LICENSE). SIMBAproduz retains all rights to its trademarks and [official logo](.github/logo.png). The logo is excluded from the MIT license. If you distribute your own version, use distinct branding and retain the code's copyright notice.

The implementation uses C++20, Win32, GDI+ and Windows SDK components. No third-party libraries are bundled in this repository. FancyZones in Microsoft PowerToys inspired the Shift-drag interaction. SMB Display implements its own editor, geometry and window placement.

The [editor images](docs/media) use two fictitious displays. The tests draw the panels in memory. The animation runs the application's cursor simulator and was encoded with FFmpeg. Building and running SMB Display does not require FFmpeg.
