/*++

Module Name:

    ErrorCodeKeys.cs

Abstract:

    Preserve the status strings assigned by the HY114 initializer.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

namespace YellowPageUAP.DataSource;

public static class ErrorCodeKeys
{
    public static string Success = "000000";
    public static string RequiredInformationIsEmpty = "000001";
    public static string MessageLengthExceedsLimit = "000002";
    public static string DatabaseServerError = "000003";
    public static string NetworkTimeout = "000004";
    public static string ApplicationServerError = "000006";
    public static string WithoutGeneratingPermission = "010001";
    public static string NoQueryPermissions = "010002";
    public static string DeleteContentDoesNotExist = "010003";
    public static string NoDeletePermissions = "010004";
    public static string ResultIsEmpty = "010005";
    public static string IMSIIsUniversalCode = "010006";
    public static string IMEIIsUniversalCode = "010007";
    public static string ScanAbnormalities = "020001";
    public static string Malformed = "020002";
    public static string CellPhoneBatteryAbnormality = "020003";
    public static string ThirdPartySignatureVerificationFails = "030001";
    public static string DataFormatIncorrect = "030002";
    public static string SignTestDecryptionFail = "030003";
    public static string ProfileDoesNotExist = "050001";
    public static string UnknownError = "050001";
}
